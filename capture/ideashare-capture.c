/*
 * ideashare-capture: captura la pantalla con wlr-screencopy (Hyprland, Sway,
 * niri, river, labwc, Wayfire…) y deja el último cuadro en memoria compartida
 * para ideashare-preload.so.
 *
 * Solo captura mientras el preload da señales de vida (heartbeat); si no, duerme.
 *
 * Uso:
 *   ideashare-capture                 servicio de captura (lo lanza el wrapper)
 *   ideashare-capture --check         sale con 0 si el compositor ofrece wlr-screencopy
 *   ideashare-capture --list-outputs  lista las pantallas (una por línea: nombre ancho alto x y)
 *
 * Archivos en $XDG_RUNTIME_DIR:
 *   ideashare-frame        cuadros para el preload (ver ideashare-frame.h)
 *   ideashare-output       nombre de la pantalla elegida; vacío o ausente = automático
 *   ideashare-status.json  estado para la barra (lo escribe este proceso cada segundo)
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <time.h>
#include <unistd.h>

#include <X11/extensions/Xrandr.h>
#include <wayland-client.h>
#include "wlr-screencopy-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"
#include "ideashare-frame.h"

#define FRAME_INTERVAL_MS 33
#define IDLE_AFTER_MS 3000
#define MAX_OUTPUTS 8

struct output {
    struct wl_output *wl;
    struct zxdg_output_v1 *xdg;
    uint32_t global_name;
    char name[32];
    int32_t x, y, w, h;         /* en el compositor (xdg-output) */
    int32_t xx, xy, xw, xh;     /* en X11, que es lo que pide la app; xw 0 = sin dato */
};

static struct wl_display *display;
static struct wl_shm *shm;
static struct zwlr_screencopy_manager_v1 *screencopy;
static struct zxdg_output_manager_v1 *xdg_output_mgr;
/* Punteros: los listeners guardan la dirección de cada salida */
static struct output *outputs[MAX_OUTPUTS];
static int n_outputs;

static struct isf_header *hdr;
static uint8_t *shared_data;
static volatile sig_atomic_t running = 1;

static char *runtime_dir;
static char forced_name[32];

/* Estado de la captura en curso */
static struct {
    uint32_t format, width, height, stride;
    bool have_shm_buffer, buffer_done, ready, failed, y_invert;
} cur;

static struct {
    int fd;
    size_t size;
    void *data;
    struct wl_shm_pool *pool;
    struct wl_buffer *buffer;
    uint32_t format, width, height, stride;
} buf = { .fd = -1 };

/* Para el archivo de estado */
static struct {
    unsigned frames_this_second;
    unsigned fps;
    time_t projecting_since;
    const struct output *last_output;
} stats;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void sleep_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static void on_signal(int sig)
{
    (void)sig;
    running = 0;
}

static char *runtime_path(const char *name)
{
    char *out;
    if (asprintf(&out, "%s/%s", runtime_dir, name) < 0)
        return NULL;
    return out;
}

/* --- xdg-output: nombre y posición lógica de cada salida --- */
static void xdg_logical_position(void *data, struct zxdg_output_v1 *o, int32_t x, int32_t y)
{
    (void)o;
    struct output *out = data;
    out->x = x;
    out->y = y;
}
static void xdg_logical_size(void *data, struct zxdg_output_v1 *o, int32_t w, int32_t h)
{
    (void)o;
    struct output *out = data;
    out->w = w;
    out->h = h;
}
static void xdg_done(void *d, struct zxdg_output_v1 *o) { (void)d; (void)o; }
static void xdg_name(void *data, struct zxdg_output_v1 *o, const char *n)
{
    (void)o;
    struct output *out = data;
    snprintf(out->name, sizeof(out->name), "%s", n);
}
static void xdg_desc(void *d, struct zxdg_output_v1 *o, const char *n) { (void)d; (void)o; (void)n; }
static const struct zxdg_output_v1_listener xdg_output_listener = {
    .logical_position = xdg_logical_position,
    .logical_size = xdg_logical_size,
    .done = xdg_done,
    .name = xdg_name,
    .description = xdg_desc,
};

static void attach_xdg_output(struct output *out)
{
    if (!xdg_output_mgr || out->xdg)
        return;
    out->xdg = zxdg_output_manager_v1_get_xdg_output(xdg_output_mgr, out->wl);
    zxdg_output_v1_add_listener(out->xdg, &xdg_output_listener, out);
}

/* La app calcula el área a capturar con la disposición de XWayland, que no siempre
 * coincide con la del compositor: se lee de XRandR y se cruza por nombre. */
static void read_x_geometry(void)
{
    /* Conexión corta: si XWayland se reinicia, el capturador no muere con él */
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy)
        return;
    int n = 0;
    XRRMonitorInfo *mon = XRRGetMonitors(dpy, DefaultRootWindow(dpy), True, &n);
    for (int i = 0; i < n_outputs; i++)
        outputs[i]->xw = 0;
    for (int m = 0; mon && m < n; m++) {
        char *name = XGetAtomName(dpy, mon[m].name);
        for (int i = 0; name && i < n_outputs; i++) {
            struct output *o = outputs[i];
            if (strcmp(o->name, name) != 0)
                continue;
            o->xx = mon[m].x;
            o->xy = mon[m].y;
            o->xw = mon[m].width;
            o->xh = mon[m].height;
        }
        if (name)
            XFree(name);
    }
    if (mon)
        XRRFreeMonitors(mon);
    XCloseDisplay(dpy);
}

/* --- registro --- */
static void registry_global(void *data, struct wl_registry *reg, uint32_t name,
                            const char *iface, uint32_t version)
{
    (void)data;
    if (strcmp(iface, wl_shm_interface.name) == 0) {
        shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    } else if (strcmp(iface, zwlr_screencopy_manager_v1_interface.name) == 0) {
        screencopy = wl_registry_bind(reg, name, &zwlr_screencopy_manager_v1_interface,
                                      version < 3 ? version : 3);
    } else if (strcmp(iface, zxdg_output_manager_v1_interface.name) == 0) {
        xdg_output_mgr = wl_registry_bind(reg, name, &zxdg_output_manager_v1_interface,
                                          version < 2 ? version : 2);
        for (int i = 0; i < n_outputs; i++)
            attach_xdg_output(outputs[i]);
    } else if (strcmp(iface, wl_output_interface.name) == 0 && n_outputs < MAX_OUTPUTS) {
        struct output *out = calloc(1, sizeof(*out));
        if (!out)
            return;
        outputs[n_outputs++] = out;
        out->global_name = name;
        out->wl = wl_registry_bind(reg, name, &wl_output_interface, 1);
        attach_xdg_output(out);
    }
}

static void registry_global_remove(void *data, struct wl_registry *reg, uint32_t name)
{
    (void)data;
    (void)reg;
    for (int i = 0; i < n_outputs; i++) {
        struct output *out = outputs[i];
        if (out->global_name != name)
            continue;
        if (out->xdg)
            zxdg_output_v1_destroy(out->xdg);
        wl_output_destroy(out->wl);
        if (stats.last_output == out)
            stats.last_output = NULL;
        outputs[i] = outputs[--n_outputs];
        free(out);
        return;
    }
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

/* --- screencopy --- */
static void frame_buffer(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t format,
                         uint32_t width, uint32_t height, uint32_t stride)
{
    (void)d;
    (void)f;
    cur.format = format;
    cur.width = width;
    cur.height = height;
    cur.stride = stride;
    cur.have_shm_buffer = true;
}
static void frame_flags(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t flags)
{
    (void)d;
    (void)f;
    cur.y_invert = flags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT;
}
static void frame_ready(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t a, uint32_t b, uint32_t c)
{
    (void)d; (void)f; (void)a; (void)b; (void)c;
    cur.ready = true;
}
static void frame_failed(void *d, struct zwlr_screencopy_frame_v1 *f)
{
    (void)d;
    (void)f;
    cur.failed = true;
}
static void frame_damage(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t x, uint32_t y,
                         uint32_t w, uint32_t h)
{
    (void)d; (void)f; (void)x; (void)y; (void)w; (void)h;
}
static void frame_dmabuf(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t fmt, uint32_t w, uint32_t h)
{
    (void)d; (void)f; (void)fmt; (void)w; (void)h;
}
static void frame_buffer_done(void *d, struct zwlr_screencopy_frame_v1 *f)
{
    (void)d;
    (void)f;
    cur.buffer_done = true;
}
static const struct zwlr_screencopy_frame_v1_listener frame_listener = {
    .buffer = frame_buffer,
    .flags = frame_flags,
    .ready = frame_ready,
    .failed = frame_failed,
    .damage = frame_damage,
    .linux_dmabuf = frame_dmabuf,
    .buffer_done = frame_buffer_done,
};

static bool ensure_buffer(void)
{
    if (buf.buffer && buf.format == cur.format && buf.width == cur.width &&
        buf.height == cur.height && buf.stride == cur.stride)
        return true;

    if (buf.buffer) {
        wl_buffer_destroy(buf.buffer);
        wl_shm_pool_destroy(buf.pool);
        munmap(buf.data, buf.size);
        close(buf.fd);
        buf.buffer = NULL;
    }

    buf.size = (size_t)cur.stride * cur.height;
    buf.fd = memfd_create("ideashare-capture", MFD_CLOEXEC);
    if (buf.fd < 0 || ftruncate(buf.fd, buf.size) < 0) {
        perror("memfd");
        return false;
    }
    buf.data = mmap(NULL, buf.size, PROT_READ | PROT_WRITE, MAP_SHARED, buf.fd, 0);
    if (buf.data == MAP_FAILED) {
        perror("mmap");
        return false;
    }
    buf.pool = wl_shm_create_pool(shm, buf.fd, buf.size);
    buf.buffer = wl_shm_pool_create_buffer(buf.pool, 0, cur.width, cur.height, cur.stride, cur.format);
    buf.format = cur.format;
    buf.width = cur.width;
    buf.height = cur.height;
    buf.stride = cur.stride;
    return true;
}

/* Pantalla elegida por el usuario si existe; si no, la que contiene el punto X11 pedido */
static struct output *pick_output(int32_t x, int32_t y)
{
    if (forced_name[0]) {
        for (int i = 0; i < n_outputs; i++)
            if (strcmp(outputs[i]->name, forced_name) == 0)
                return outputs[i];
    }
    for (int i = 0; i < n_outputs; i++) {
        struct output *o = outputs[i];
        if (o->xw && x >= o->xx && y >= o->xy && x < o->xx + o->xw && y < o->xy + o->xh)
            return o;
    }
    return n_outputs ? outputs[0] : NULL;
}

static void read_forced_output(void)
{
    char *path = runtime_path("ideashare-output");
    forced_name[0] = 0;
    FILE *f = path ? fopen(path, "r") : NULL;
    if (f) {
        if (fgets(forced_name, sizeof(forced_name), f))
            forced_name[strcspn(forced_name, " \t\r\n")] = 0;
        fclose(f);
    }
    free(path);
    if (strcmp(forced_name, "auto") == 0)
        forced_name[0] = 0;
}

/* Copia el cuadro al archivo compartido, convirtiendo a BGRX si hace falta.
 * shortcut: no rota; Hyprland ya entrega las pantallas giradas derechas. Si en otro
 * compositor salen giradas, aplicar aquí la transformación de wl_output. */
static void publish_frame(void)
{
    uint32_t w = buf.width, h = buf.height;
    uint32_t dst_stride = w * 4;
    if ((uint64_t)dst_stride * h > ISF_DATA_SIZE)
        h = ISF_DATA_SIZE / dst_stride;
    bool swap_rb = buf.format == WL_SHM_FORMAT_ABGR8888 || buf.format == WL_SHM_FORMAT_XBGR8888;

    __atomic_add_fetch(&hdr->seq, 1, __ATOMIC_ACQ_REL); /* impar: escribiendo */
    for (uint32_t row = 0; row < h; row++) {
        uint32_t src_row = cur.y_invert ? buf.height - 1 - row : row;
        const uint8_t *src = (const uint8_t *)buf.data + (size_t)src_row * buf.stride;
        uint8_t *dst = shared_data + (size_t)row * dst_stride;
        if (!swap_rb) {
            memcpy(dst, src, dst_stride);
        } else {
            for (uint32_t px = 0; px < w; px++) {
                dst[px * 4 + 0] = src[px * 4 + 2];
                dst[px * 4 + 1] = src[px * 4 + 1];
                dst[px * 4 + 2] = src[px * 4 + 0];
                dst[px * 4 + 3] = 0xff;
            }
        }
    }
    hdr->width = w;
    hdr->height = h;
    hdr->stride = dst_stride;
    __atomic_add_fetch(&hdr->seq, 1, __ATOMIC_ACQ_REL); /* par: listo */
}

static bool format_supported(uint32_t f)
{
    return f == WL_SHM_FORMAT_XRGB8888 || f == WL_SHM_FORMAT_ARGB8888 ||
           f == WL_SHM_FORMAT_XBGR8888 || f == WL_SHM_FORMAT_ABGR8888;
}

static bool capture_once(struct output *out)
{
    memset(&cur, 0, sizeof(cur));
    struct zwlr_screencopy_frame_v1 *frame =
        zwlr_screencopy_manager_v1_capture_output(screencopy, 1, out->wl);
    zwlr_screencopy_frame_v1_add_listener(frame, &frame_listener, NULL);

    uint32_t version = zwlr_screencopy_frame_v1_get_version(frame);
    /* v3 avisa con buffer_done; antes de v3 basta con el evento buffer */
    while (running && !cur.failed &&
           !(cur.have_shm_buffer && (version < 3 || cur.buffer_done))) {
        if (wl_display_dispatch(display) < 0)
            goto fail;
    }
    if (cur.failed || !cur.have_shm_buffer || !format_supported(cur.format)) {
        if (cur.have_shm_buffer && !format_supported(cur.format))
            fprintf(stderr, "ideashare-capture: formato no soportado 0x%x\n", cur.format);
        goto fail;
    }
    if (!ensure_buffer())
        goto fail;

    zwlr_screencopy_frame_v1_copy(frame, buf.buffer);
    while (running && !cur.ready && !cur.failed) {
        if (wl_display_dispatch(display) < 0)
            goto fail;
    }
    if (cur.ready)
        publish_frame();
    zwlr_screencopy_frame_v1_destroy(frame);
    return cur.ready;

fail:
    zwlr_screencopy_frame_v1_destroy(frame);
    return false;
}

/* Estado para la barra; se escribe con rename para que nunca se lea a medias */
static void write_status(bool projecting)
{
    char *path = runtime_path("ideashare-status.json");
    char *tmp = runtime_path("ideashare-status.json.tmp");
    FILE *f = tmp ? fopen(tmp, "w") : NULL;
    if (f) {
        const struct output *o = stats.last_output;
        fprintf(f,
                "{\"state\":\"%s\",\"output\":\"%s\",\"width\":%u,\"height\":%u,"
                "\"fps\":%u,\"since\":%lld,\"forcedOutput\":\"%s\",\"pid\":%d,\"updated\":%lld}\n",
                projecting ? "projecting" : "idle",
                projecting && o ? o->name : "",
                projecting ? hdr->width : 0, projecting ? hdr->height : 0,
                projecting ? stats.fps : 0,
                projecting ? (long long)stats.projecting_since : 0LL,
                forced_name, (int)getpid(), (long long)time(NULL));
        fclose(f);
        rename(tmp, path);
    }
    free(path);
    free(tmp);
}

static bool connect_wayland(void)
{
    display = wl_display_connect(NULL);
    if (!display)
        return false;
    struct wl_registry *reg = wl_display_get_registry(display);
    wl_registry_add_listener(reg, &registry_listener, NULL);
    wl_display_roundtrip(display);
    wl_display_roundtrip(display);
    return true;
}

static int list_outputs(void)
{
    for (int i = 0; i < n_outputs; i++)
        printf("%s %d %d %d %d\n", outputs[i]->name[0] ? outputs[i]->name : "?",
               outputs[i]->w, outputs[i]->h, outputs[i]->x, outputs[i]->y);
    return 0;
}

int main(int argc, char **argv)
{
    bool check_only = argc > 1 && strcmp(argv[1], "--check") == 0;
    bool list_only = argc > 1 && strcmp(argv[1], "--list-outputs") == 0;

    const char *rt = getenv("XDG_RUNTIME_DIR");
    runtime_dir = strdup(rt ? rt : "/tmp");

    if (!connect_wayland()) {
        fprintf(stderr, "ideashare-capture: no hay conexión Wayland\n");
        return 2;
    }
    if (list_only)
        return list_outputs();
    if (!shm || !screencopy) {
        fprintf(stderr, "ideashare-capture: el compositor no ofrece wlr-screencopy\n");
        return 2;
    }
    if (check_only)
        return 0;

    prctl(PR_SET_PDEATHSIG, SIGTERM);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    char *path = getenv("ISF_PATH") ? strdup(getenv("ISF_PATH")) : runtime_path("ideashare-frame");
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0 || ftruncate(fd, ISF_FILE_SIZE) < 0) {
        perror(path);
        return 1;
    }
    void *map = mmap(NULL, ISF_FILE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    hdr = map;
    shared_data = (uint8_t *)map + ISF_DATA_OFFSET;
    memset(hdr, 0, sizeof(*hdr));
    hdr->magic = ISF_MAGIC;
    fprintf(stderr, "ideashare-capture: listo, %d pantalla(s), archivo %s\n", n_outputs, path);

    uint64_t last_tick = 0, last_roundtrip = 0;
    bool was_projecting = false;
    read_forced_output();
    write_status(false);

    while (running) {
        /* Capturar una pantalla recién desconectada es un error fatal de protocolo:
         * empezar de nuevo, sobre el mismo archivo que ya tiene mapeado el preload */
        if (wl_display_get_error(display)) {
            sleep_ms(500);
            execv("/proc/self/exe", argv);
            break;
        }
        uint64_t t = now_ms();
        uint64_t hb = hdr->heartbeat_ms;
        bool projecting = hb != 0 && t - hb <= IDLE_AFTER_MS;

        if (projecting && !was_projecting)
            stats.projecting_since = time(NULL);
        was_projecting = projecting;

        if (t - last_tick >= 1000) {
            read_forced_output();
            read_x_geometry();
            stats.fps = stats.frames_this_second;
            stats.frames_this_second = 0;
            write_status(projecting);
            last_tick = t;
        }

        if (!projecting) {
            /* Nadie está proyectando: atender cambios de pantallas y dormir */
            if (t - last_roundtrip > 1000) {
                wl_display_roundtrip(display);
                last_roundtrip = t;
            }
            sleep_ms(100);
            continue;
        }

        struct output *out = pick_output(hdr->want_x, hdr->want_y);
        if (out && capture_once(out)) {
            stats.frames_this_second++;
            stats.last_output = out;
        } else {
            sleep_ms(200);
        }
        long spent = (long)(now_ms() - t);
        if (spent < FRAME_INTERVAL_MS)
            sleep_ms(FRAME_INTERVAL_MS - spent);
    }

    wl_display_disconnect(display);
    unlink(path);
    char *status = runtime_path("ideashare-status.json");
    if (status)
        unlink(status);
    return 0;
}
