/*
 * ideashare-preload.so: se carga con LD_PRELOAD en IdeaShareKeyApp.
 *
 * El capturador X11 de Huawei lee la ventana raíz con XGetImage/XShmGetImage,
 * que en XWayland no contienen el escritorio. Aquí se sustituyen esas dos
 * llamadas (solo sobre la ventana raíz) por el cuadro que publica
 * ideashare-capture desde Wayland (wlr-screencopy).
 *
 * La app trae su propio glibc 2.34: este archivo solo usa funciones básicas de
 * libc y resuelve las de Xlib con dlsym, sin enlazar contra libX11.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <X11/Xlib.h>
#include <X11/extensions/XShm.h>
#include "ideashare-frame.h"

#define FIRST_FRAME_WAIT_MS 1000

typedef XImage *(*XGetImage_t)(Display *, Drawable, int, int, unsigned int, unsigned int,
                               unsigned long, int);
typedef Bool (*XShmGetImage_t)(Display *, Drawable, XImage *, int, int, unsigned long);
typedef Window (*XDefaultRootWindow_t)(Display *);
typedef int (*XDefaultScreen_t)(Display *);
typedef Visual *(*XDefaultVisual_t)(Display *, int);
typedef int (*XDefaultDepth_t)(Display *, int);
typedef XImage *(*XCreateImage_t)(Display *, Visual *, unsigned int, int, int, char *,
                                  unsigned int, unsigned int, int, int);

static struct isf_header *hdr;
static const uint8_t *frame_data;
static int map_tried;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void *xsym(const char *name)
{
    void *p = dlsym(RTLD_NEXT, name);
    return p ? p : dlsym(RTLD_DEFAULT, name);
}

static int map_frame(void)
{
    if (hdr)
        return 1;
    if (map_tried)
        return 0;
    map_tried = 1;

    char path[512];
    const char *p = getenv("ISF_PATH");
    if (p) {
        strncpy(path, p, sizeof(path) - 1);
        path[sizeof(path) - 1] = 0;
    } else {
        const char *rt = getenv("XDG_RUNTIME_DIR");
        const char *base = rt ? rt : "/tmp";
        size_t n = strlen(base);
        if (n + 20 > sizeof(path))
            return 0;
        memcpy(path, base, n);
        memcpy(path + n, "/ideashare-frame", 17);
    }

    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return 0;
    void *map = mmap(NULL, ISF_FILE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (map == MAP_FAILED)
        return 0;
    if (((struct isf_header *)map)->magic != ISF_MAGIC) {
        munmap(map, ISF_FILE_SIZE);
        return 0;
    }
    hdr = map;
    frame_data = (const uint8_t *)map + ISF_DATA_OFFSET;
    return 1;
}

static int is_root(Display *dpy, Drawable d)
{
    static XDefaultRootWindow_t root_fn;
    if (!root_fn)
        root_fn = (XDefaultRootWindow_t)xsym("XDefaultRootWindow");
    return root_fn && d == root_fn(dpy);
}

/* Escala el cuadro completo (fw×fh) a w×h por vecino más cercano, conservando
 * la proporción: lo que sobra queda en negro. Se usa cuando el usuario eligió
 * una pantalla cuyo tamaño no coincide con el que pide la app. */
static void scale_frame(char *dst, int dst_stride, int w, int h, int fw, int fh, int fs)
{
    long long sw = w, sh = (long long)fh * w / fw;
    if (sh > h) {
        sh = h;
        sw = (long long)fw * h / fh;
    }
    int ox = (int)((w - sw) / 2), oy = (int)((h - sh) / 2);

    for (int row = 0; row < h; row++) {
        uint32_t *d = (uint32_t *)(dst + (size_t)row * dst_stride);
        int r = row - oy;
        if (r < 0 || r >= sh) {
            memset(d, 0, (size_t)w * 4);
            continue;
        }
        const uint32_t *s = (const uint32_t *)(frame_data + (size_t)(r * fh / sh) * fs);
        for (int col = 0; col < w; col++) {
            int c = col - ox;
            d[col] = (c < 0 || c >= sw) ? 0 : s[c * fw / sw];
        }
    }
}

/* Copia el rectángulo (x,y,w,h) del escritorio a dst (BGRX, 32 bpp). Lo que no
 * cae dentro de la salida capturada queda en negro. */
static void fill_rect(char *dst, int dst_stride, int x, int y, int w, int h)
{
    hdr->want_x = x;
    hdr->want_y = y;
    hdr->heartbeat_ms = now_ms();

    if (hdr->seq == 0) {
        /* Primer cuadro: el capturador acaba de despertar */
        uint64_t deadline = now_ms() + FIRST_FRAME_WAIT_MS;
        while (hdr->seq == 0 && now_ms() < deadline)
            usleep(5000);
    }

    for (int attempt = 0; attempt < 4; attempt++) {
        uint32_t s1 = __atomic_load_n(&hdr->seq, __ATOMIC_ACQUIRE);
        if (s1 & 1) {
            usleep(1000);
            continue;
        }
        int ox = hdr->out_x, oy = hdr->out_y;
        int fw = (int)hdr->width, fh = (int)hdr->height, fs = (int)hdr->stride;
        /* Escala ≠ 1: el cuadro viene en píxeles físicos y x,y en lógicos */
        int scaled_output = hdr->logical_w > 0 && hdr->logical_w != fw;
        if ((hdr->forced || scaled_output) && fw > 0 && fh > 0 && (fw != w || fh != h)) {
            scale_frame(dst, dst_stride, w, h, fw, fh, fs);
            if (__atomic_load_n(&hdr->seq, __ATOMIC_ACQUIRE) == s1)
                return;
            continue;
        }
        if (hdr->forced) {
            /* Mismo tamaño: copiar la pantalla elegida tal cual, sin importar x,y */
            ox = x;
            oy = y;
        }
        for (int row = 0; row < h; row++) {
            char *d = dst + (size_t)row * dst_stride;
            int sy = y + row - oy;
            if (sy < 0 || sy >= fh || fw <= 0) {
                memset(d, 0, (size_t)w * 4);
                continue;
            }
            int sx = x - ox, lead = 0, n = w;
            if (sx < 0) {
                lead = -sx;
                sx = 0;
                n -= lead;
            }
            if (sx + n > fw)
                n = fw - sx;
            if (n < 0)
                n = 0;
            if (lead > w)
                lead = w;
            memset(d, 0, (size_t)lead * 4);
            memcpy(d + (size_t)lead * 4, frame_data + (size_t)sy * fs + (size_t)sx * 4, (size_t)n * 4);
            if (lead + n < w)
                memset(d + (size_t)(lead + n) * 4, 0, (size_t)(w - lead - n) * 4);
        }
        if (__atomic_load_n(&hdr->seq, __ATOMIC_ACQUIRE) == s1)
            return;
    }
}

XImage *XGetImage(Display *dpy, Drawable d, int x, int y, unsigned int w, unsigned int h,
                  unsigned long plane_mask, int format)
{
    static XGetImage_t real;
    if (!real)
        real = (XGetImage_t)xsym("XGetImage");

    if (format == ZPixmap && is_root(dpy, d) && map_frame()) {
        XDefaultScreen_t scr_fn = (XDefaultScreen_t)xsym("XDefaultScreen");
        XDefaultVisual_t vis_fn = (XDefaultVisual_t)xsym("XDefaultVisual");
        XDefaultDepth_t depth_fn = (XDefaultDepth_t)xsym("XDefaultDepth");
        XCreateImage_t create_fn = (XCreateImage_t)xsym("XCreateImage");
        if (scr_fn && vis_fn && depth_fn && create_fn) {
            int scr = scr_fn(dpy);
            int depth = depth_fn(dpy, scr);
            char *data = malloc((size_t)w * h * 4);
            if (data && (depth == 24 || depth == 32)) {
                XImage *img = create_fn(dpy, vis_fn(dpy, scr), depth, ZPixmap, 0, data, w, h, 32, 0);
                if (img && img->bits_per_pixel == 32) {
                    fill_rect(img->data, img->bytes_per_line, x, y, (int)w, (int)h);
                    return img;
                }
                if (img)
                    img->f.destroy_image(img); /* libera también data */
                else
                    free(data);
            } else {
                free(data);
            }
        }
    }
    return real ? real(dpy, d, x, y, w, h, plane_mask, format) : NULL;
}

Bool XShmGetImage(Display *dpy, Drawable d, XImage *image, int x, int y, unsigned long plane_mask)
{
    static XShmGetImage_t real;
    if (!real)
        real = (XShmGetImage_t)xsym("XShmGetImage");

    if (image && image->bits_per_pixel == 32 && image->format == ZPixmap &&
        is_root(dpy, d) && map_frame()) {
        fill_rect(image->data, image->bytes_per_line, x, y, image->width, image->height);
        return True;
    }
    return real ? real(dpy, d, image, x, y, plane_mask) : False;
}
