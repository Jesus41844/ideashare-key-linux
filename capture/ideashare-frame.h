/* Formato del archivo de memoria compartida entre ideashare-capture y el preload. */
#ifndef IDEASHARE_FRAME_H
#define IDEASHARE_FRAME_H

#include <stdint.h>

#define ISF_MAGIC 0x33465349u /* "ISF3" */
/* Hasta 8K (o el mismo número de píxeles en vertical); el archivo es disperso */
#define ISF_DATA_SIZE ((uint64_t)7680 * 4320 * 4)

struct isf_header {
    uint32_t magic;
    /* Escribe el preload: punto (coordenadas X11) que quiere capturar */
    volatile int32_t want_x, want_y;
    volatile uint64_t heartbeat_ms;   /* último acceso del preload (CLOCK_MONOTONIC) */
    /* Escribe el capturador; seq impar = escribiendo */
    volatile uint32_t seq;
    uint32_t width, height, stride;   /* píxeles XRGB8888 (BGRX en memoria), ya rotados */
};

#define ISF_DATA_OFFSET 4096
#define ISF_FILE_SIZE (ISF_DATA_OFFSET + ISF_DATA_SIZE)

#endif
