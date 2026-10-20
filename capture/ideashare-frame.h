/* Formato del archivo de memoria compartida entre ideashare-capture y el preload. */
#ifndef IDEASHARE_FRAME_H
#define IDEASHARE_FRAME_H

#include <stdint.h>

#define ISF_MAGIC 0x32465349u /* "ISF2" */
#define ISF_MAX_W 3840
#define ISF_MAX_H 2160
#define ISF_DATA_SIZE ((uint64_t)ISF_MAX_W * ISF_MAX_H * 4)

struct isf_header {
    uint32_t magic;
    /* Escribe el preload: punto (coordenadas X11 = layout del compositor) que quiere capturar */
    volatile int32_t want_x, want_y;
    volatile uint64_t heartbeat_ms;   /* último acceso del preload (CLOCK_MONOTONIC) */
    /* Escribe el capturador; seq impar = escribiendo */
    volatile uint32_t seq;
    int32_t out_x, out_y;             /* posición de la salida capturada en el layout */
    uint32_t width, height, stride;   /* píxeles XRGB8888 (BGRX en memoria) */
    /* 1 = el usuario eligió una pantalla concreta: el preload escala el cuadro
     * entero al tamaño que pide la app en vez de recortar por coordenadas */
    volatile uint32_t forced;
    char out_name[32];
    /* Tamaño lógico de la salida (el que ve XWayland). Si difiere de width×height
     * (pantallas con escala ≠ 1), el preload escala en vez de recortar. */
    int32_t logical_w, logical_h;
};

#define ISF_DATA_OFFSET 4096
#define ISF_FILE_SIZE (ISF_DATA_OFFSET + ISF_DATA_SIZE)

#endif
