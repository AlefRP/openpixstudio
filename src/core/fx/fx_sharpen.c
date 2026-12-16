/* fx_sharpen.c — nitidez: realça a diferença entre o pixel e a sua vizinhança. */
#include "fx_common.h"

#include <math.h>

static inline float channel_at(const PxRaster *r, int x, int y, int c) {
    x = px_clampi(x, 0, r->width - 1);
    y = px_clampi(y, 0, r->height - 1);
    return px_unit(px_raster_at(r, x, y)[c]);
}

/* ---------------------------------------------------------------------------
 * Tornar nítido: núcleo 3 × 3 (o pixel menos a média dos 4 vizinhos diretos).
 * ------------------------------------------------------------------------- */

enum { SH_AMOUNT };

static void sharpen(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float amount = px_clampf(e->v[SH_AMOUNT], 1.0f, 500.0f) / 100.0f;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                float center = channel_at(src, x, y, c);
                float around = channel_at(src, x - 1, y, c) + channel_at(src, x + 1, y, c) +
                               channel_at(src, x, y - 1, c) + channel_at(src, x, y + 1, c);
                d[c] = px_byte(center + amount * (4.0f * center - around));
            }
            d[3] = px_raster_at(src, x, y)[3];
        }
    }
}

const PxEffectInfo px_fx_sharpen = {
    .id = "sharpen",
    .name = "Tornar nítido",
    .group = PX_FXG_SHARPEN,
    .run = sharpen,
    .param_count = 1,
    .params = {{"amount", "Intensidade", PX_PARAM_INT, 1, 500, 100, 1, "%", NULL}},
};

/* ---------------------------------------------------------------------------
 * Máscara de nitidez: soma à imagem a diferença entre ela e uma cópia desfocada.
 * ------------------------------------------------------------------------- */

enum { UM_AMOUNT, UM_RADIUS, UM_THRESHOLD };

static void unsharp_mask(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    PxRaster *blurred = px_raster_new(src->width, src->height);
    px_gaussian_blur(src, blurred, e->v[UM_RADIUS]);
    float amount = px_clampf(e->v[UM_AMOUNT], 1.0f, 500.0f) / 100.0f;
    float limit = px_clampf(e->v[UM_THRESHOLD], 0.0f, 255.0f) / 255.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4, *b = blurred->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        for (int c = 0; c < 3; ++c) {
            float v = px_unit(s[c]), diff = v - px_unit(b[c]);
            d[c] = fabsf(diff) >= limit ? px_byte(v + amount * diff) : s[c];
        }
        d[3] = s[3];
    }
    px_raster_release(blurred);
}

const PxEffectInfo px_fx_unsharp_mask = {
    .id = "unsharp_mask",
    .name = "Máscara de nitidez",
    .group = PX_FXG_SHARPEN,
    .run = unsharp_mask,
    .param_count = 3,
    .params = {{"amount", "Intensidade", PX_PARAM_INT, 1, 500, 100, 1, "%", NULL},
               {"radius", "Raio", PX_PARAM_FLOAT, 0.1f, 250, 1, 0.1f, "px", NULL},
               {"threshold", "Limiar", PX_PARAM_INT, 0, 255, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Passa-alta: só os detalhes finos sobre cinza médio. Base para nitidez por
 * mesclagem (camada em Sobrepor ou Luz suave).
 * ------------------------------------------------------------------------- */

enum { HP_RADIUS };

static void high_pass(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    PxRaster *blurred = px_raster_new(src->width, src->height);
    px_gaussian_blur(src, blurred, e->v[HP_RADIUS]);
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4, *b = blurred->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        for (int c = 0; c < 3; ++c) d[c] = px_byte(0.5f + px_unit(s[c]) - px_unit(b[c]));
        d[3] = s[3];
    }
    px_raster_release(blurred);
}

const PxEffectInfo px_fx_high_pass = {
    .id = "high_pass",
    .name = "Passa-alta",
    .group = PX_FXG_OTHER,
    .run = high_pass,
    .param_count = 1,
    .params = {{"radius", "Raio", PX_PARAM_FLOAT, 0.1f, 250, 10, 0.1f, "px", NULL}},
};

/* ---------------------------------------------------------------------------
 * Nitidez inteligente (especificacao/22): máscara de nitidez com desfoque
 * gaussiano ou de lente (disco), corte suave do detalhe miúdo (ruído) e
 * atenuação nas sombras e nos realces.
 * ------------------------------------------------------------------------- */

enum { SS_AMOUNT, SS_RADIUS, SS_NOISE, SS_REMOVE, SS_SHADOW_FADE, SS_HIGHLIGHT_FADE };

static void smart_sharpen(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const float amount = px_clampf(e->v[SS_AMOUNT], 1.0f, 500.0f) / 100.0f;
    const float radius = px_clampf(e->v[SS_RADIUS], 0.1f, 64.0f);
    const float noise = px_clampf(e->v[SS_NOISE], 0.0f, 100.0f) / 100.0f * 0.1f;
    const float shadow_fade = px_clampf(e->v[SS_SHADOW_FADE], 0.0f, 100.0f) / 100.0f;
    const float highlight_fade = px_clampf(e->v[SS_HIGHLIGHT_FADE], 0.0f, 100.0f) / 100.0f;
    PxRaster *blurred = px_raster_new(src->width, src->height);
    if (e->v[SS_REMOVE] != 0.0f) { /* lente: disco do mesmo raio */
        PxEffect disk;
        px_effect_init(&disk, PX_FX_LENS_BLUR);
        px_effect_set(&disk, "radius", px_maxf(1.0f, roundf(radius)));
        px_effect_set(&disk, "iris", 6.0f);
        px_effect_run(&disk, src, blurred);
    } else {
        px_gaussian_blur(src, blurred, radius);
    }
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4, *b = blurred->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float luma = fx_luma(s);
        float fade = px_maxf(shadow_fade * px_clamp01((0.25f - luma) / 0.25f),
                             highlight_fade * px_clamp01((luma - 0.75f) / 0.25f));
        for (int c = 0; c < 3; ++c) {
            float detail = px_unit(s[c]) - px_unit(b[c]);
            float cored = detail > 0.0f ? px_maxf(0.0f, detail - noise) : px_minf(0.0f, detail + noise);
            d[c] = px_byte(px_unit(s[c]) + amount * cored * (1.0f - fade));
        }
        d[3] = s[3];
    }
    px_raster_release(blurred);
}

const PxEffectInfo px_fx_smart_sharpen = {
    .id = "smart_sharpen",
    .name = "Nitidez inteligente",
    .group = PX_FXG_SHARPEN,
    .run = smart_sharpen,
    .param_count = 6,
    .params = {{"amount", "Quantidade", PX_PARAM_INT, 1, 500, 200, 1, "%", NULL},
               {"radius", "Raio", PX_PARAM_FLOAT, 0.1f, 64, 1, 0.1f, "px", NULL},
               {"noise", "Reduzir ruído", PX_PARAM_INT, 0, 100, 10, 1, "%", NULL},
               {"remove", "Remover", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Desfoque gaussiano|Desfoque de lente"},
               {"shadow_fade", "Atenuar nas sombras", PX_PARAM_INT, 0, 100, 0, 1, "%", NULL},
               {"highlight_fade", "Atenuar nos realces", PX_PARAM_INT, 0, 100, 0, 1, "%", NULL}},
};
