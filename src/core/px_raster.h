/*
 * px_raster.h — imagem RGBA de 8 bits com contagem de referências.
 *
 * Vários donos podem apontar para o mesmo raster (documento atual e estados do
 * histórico). Antes de alterar pixels, chame px_raster_make_unique(): se houver
 * outros donos, você recebe uma cópia só sua ("cópia na escrita").
 */
#ifndef PX_RASTER_H
#define PX_RASTER_H

#include "px_base.h"

typedef struct PxRaster {
    int width, height;
    int refcount;
    uint8_t *data; /* width * height * 4 bytes, linha a linha */
} PxRaster;

typedef enum PxResample {
    PX_RESAMPLE_NEAREST,
    PX_RESAMPLE_BILINEAR,
    PX_RESAMPLE_BICUBIC,
    PX_RESAMPLE_COUNT
} PxResample;

/* Criação: o raster nasce com refcount = 1. */
PxRaster *px_raster_new(int width, int height); /* transparente */
PxRaster *px_raster_new_filled(int width, int height, PxColor8 color);
PxRaster *px_raster_from_rgba(int width, int height, const uint8_t *rgba);
PxRaster *px_raster_clone(const PxRaster *src);

/* Contagem de referências. release aceita NULL. */
PxRaster *px_raster_retain(PxRaster *r);
void px_raster_release(PxRaster *r);
void px_raster_make_unique(PxRaster **r);

static inline uint8_t *px_raster_at(const PxRaster *r, int x, int y) {
    return r->data + ((size_t)y * (size_t)r->width + (size_t)x) * 4u;
}

static inline size_t px_raster_bytes(const PxRaster *r) {
    return (size_t)r->width * (size_t)r->height * 4u;
}

/* Menor retângulo com pixels de alfa > 0, em coordenadas do raster; false se for todo transparente. */
bool px_raster_content_bounds(const PxRaster *r, PxRect *out);

/* Recorte: área em coordenadas do raster; o que cair fora vira transparente. */
PxRaster *px_raster_crop(const PxRaster *src, PxRect area);
PxRaster *px_raster_flipped(const PxRaster *src, bool horizontal);
/* Gira em quartos de volta no sentido horário (1 = 90°, 2 = 180°, 3 = 270°). */
PxRaster *px_raster_rotated(const PxRaster *src, int quarter_turns_cw);
PxRaster *px_raster_resampled(const PxRaster *src, int width, int height, PxResample filter);


/*
 * Operações geométricas genéricas sobre buffers com bpp bytes por pixel.
 * Servem tanto para rasters (bpp = 4) quanto para máscaras (bpp = 1).
 */
void px_pixels_crop(const uint8_t *src, int sw, int sh, int bpp, PxRect area, uint8_t *dst);
void px_pixels_flip(const uint8_t *src, int w, int h, int bpp, bool horizontal, uint8_t *dst);
void px_pixels_rotate(const uint8_t *src, int w, int h, int bpp, int quarter_turns_cw, uint8_t *dst);

#endif
