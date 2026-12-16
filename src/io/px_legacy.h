/*
 * px_legacy.h — utilitários internos dos codecs próprios de imagem (PCX, WBMP,
 * PNM/PAM/PFM, Radiance HDR, Pixar e Cineon/DPX).
 *
 * Buffer de saída, leitura/escrita de inteiros e floats em ordem definida, e as
 * conversões de RGBA para os formatos sem alfa (composição sobre branco e
 * luminância). Implementações próprias, a partir das especificações públicas
 * citadas em specs/09-formatos-de-arquivo.md; não vêm de material de terceiros.
 */
#ifndef PX_LEGACY_H
#define PX_LEGACY_H

#include "core/px_base.h"

#include <string.h>

/* Buffer de bytes que cresce sob demanda; libere `data` com free(). */
typedef struct PxBytes {
    uint8_t *data;
    size_t size, cap;
} PxBytes;

static inline void px_bytes_reserve(PxBytes *b, size_t extra) {
    if (extra <= b->cap - b->size) return;
    const size_t need = b->size + extra;
    size_t cap = b->cap ? b->cap : 4096u;
    while (cap < need) {
        if (cap > (size_t)-1 / 2u) {
            cap = need;
            break;
        }
        cap *= 2u;
    }
    b->data = px_realloc(b->data, cap);
    b->cap = cap;
}

static inline void px_bytes_put(PxBytes *b, const void *data, size_t size) {
    if (size == 0) return;
    px_bytes_reserve(b, size);
    memcpy(b->data + b->size, data, size);
    b->size += size;
}

static inline void px_bytes_u8(PxBytes *b, uint8_t v) { px_bytes_put(b, &v, 1); }

/* Inteiros em ordem explícita (independente da ordem da máquina). */
static inline void px_wr_u16le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static inline void px_wr_u16be(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static inline void px_wr_u32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static inline void px_wr_u32be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static inline uint16_t px_rd_u16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline uint16_t px_rd_u16be(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }

static inline uint32_t px_rd_u32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint32_t px_rd_u32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static inline float px_f32_from_bits(uint32_t bits) {
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

static inline uint32_t px_f32_bits(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
}

/*
 * Formato sem alfa: o pixel RGBA é composto sobre branco. Mesma fórmula de
 * flatten_on_white (px_image.c), para o resultado bater com o das outras
 * exportações opacas.
 */
static inline void px_legacy_rgb_on_white(const uint8_t *rgba, uint8_t rgb[3]) {
    const float a = px_unit(rgba[3]);
    for (int c = 0; c < 3; ++c) rgb[c] = px_byte(px_unit(rgba[c]) * a + (1.0f - a));
}

/* Luminância Rec. 601 arredondada (0,299 R + 0,587 G + 0,114 B). */
static inline uint8_t px_legacy_luma(const uint8_t rgb[3]) {
    return (uint8_t)((299u * rgb[0] + 587u * rgb[1] + 114u * rgb[2] + 500u) / 1000u);
}

static inline uint8_t px_legacy_luma_rgba(const uint8_t *rgba) {
    uint8_t rgb[3];
    px_legacy_rgb_on_white(rgba, rgb);
    return px_legacy_luma(rgb);
}

#endif
