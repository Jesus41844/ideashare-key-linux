/*
 * grab-test: imita al capturador X11 de la app de Huawei para probar
 * ideashare-preload.so sin la llave. Lee la ventana raíz con XGetImage y
 * XShmGetImage y guarda el resultado en un PPM.
 *
 *   ideashare-capture &
 *   LD_PRELOAD=./ideashare-preload.so ./grab-test salida.ppm [ancho alto x y]
 *
 * Sin el preload, en Wayland XGetImage falla (eso es lo que le pasa a la app).
 */
#include <stdio.h>
#include <stdlib.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>

static int ignore_errors(Display *d, XErrorEvent *e)
{
    (void)d;
    fprintf(stderr, "grab-test: error X %d\n", e->error_code);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "uso: %s salida.ppm [ancho alto x y]\n", argv[0]);
        return 1;
    }
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "grab-test: sin DISPLAY\n");
        return 1;
    }
    XSetErrorHandler(ignore_errors);
    int scr = DefaultScreen(dpy);
    Window root = RootWindow(dpy, scr);
    unsigned w = argc > 3 ? atoi(argv[2]) : 1366, h = argc > 3 ? atoi(argv[3]) : 768;
    int x = argc > 5 ? atoi(argv[4]) : 0, y = argc > 5 ? atoi(argv[5]) : 0;

    /* Igual que InitWindowImage de la app */
    XImage *probe = XGetImage(dpy, root, x, y, w, h, AllPlanes, ZPixmap);
    printf("XGetImage: %s\n", probe ? "ok" : "FALLÓ");
    if (!probe)
        return 2;
    XDestroyImage(probe);

    /* Igual que ScreenCaptureProcess: XShmGetImage en bucle */
    XShmSegmentInfo shminfo;
    XImage *img = XShmCreateImage(dpy, DefaultVisual(dpy, scr), DefaultDepth(dpy, scr), ZPixmap,
                                  NULL, &shminfo, w, h);
    shminfo.shmid = shmget(IPC_PRIVATE, img->bytes_per_line * img->height, IPC_CREAT | 0600);
    shminfo.shmaddr = img->data = shmat(shminfo.shmid, NULL, 0);
    shminfo.readOnly = False;
    XShmAttach(dpy, &shminfo);
    XSync(dpy, False);
    shmctl(shminfo.shmid, IPC_RMID, NULL);

    Bool ok = False;
    for (int i = 0; i < 10; i++)
        ok = XShmGetImage(dpy, root, img, x, y, AllPlanes);
    printf("XShmGetImage: %s (%ux%u, %d bpp)\n", ok ? "ok" : "FALLÓ", w, h, img->bits_per_pixel);
    if (!ok)
        return 3;

    FILE *f = fopen(argv[1], "wb");
    fprintf(f, "P6 %u %u 255\n", w, h);
    for (unsigned r = 0; r < h; r++) {
        const unsigned char *p = (const unsigned char *)img->data + (size_t)r * img->bytes_per_line;
        for (unsigned c = 0; c < w; c++) {
            fputc(p[c * 4 + 2], f);
            fputc(p[c * 4 + 1], f);
            fputc(p[c * 4 + 0], f);
        }
    }
    fclose(f);
    XShmDetach(dpy, &shminfo);
    shmdt(shminfo.shmaddr);
    XCloseDisplay(dpy);
    return 0;
}
