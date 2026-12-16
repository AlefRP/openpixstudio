/*
 * fx_other.c — filtros dos grupos Outros e Vídeo (especificacao/22): HSB/HSL,
 * Personalizado, Cores NTSC e Desentrelaçar.
 */
#include "fx_common.h"

#include <math.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * HSB/HSL: grava matiz, saturação e brilho (ou luminosidade) nos canais R, G e
 * B, ou faz o caminho de volta.
 * ------------------------------------------------------------------------- */

enum { HB_MODE };

static void rgb_to_hsb(float r, float g, float b, float *h, float *s, float *v) {
    float mx = px_maxf(r, px_maxf(g, b)), mn = px_minf(r, px_minf(g, b)), l;
    fx_rgb_to_hsl(r, g, b, h, s, &l); /* mesmo matiz */
    *v = mx;
    *s = mx > 1e-6f ? (mx - mn) / mx : 0.0f;
}

static void hsb_to_rgb(float h, float s, float v, float *r, float *g, float *b) {
    float hh = (h - floorf(h)) * 6.0f, c = v * s, x = c * (1.0f - fabsf(fmodf(hh, 2.0f) - 1.0f)), m = v - c;
    float rgb[3] = {0, 0, 0};
    switch ((int)hh % 6) {
    case 0: rgb[0] = c, rgb[1] = x; break;
    case 1: rgb[0] = x, rgb[1] = c; break;
    case 2: rgb[1] = c, rgb[2] = x; break;
    case 3: rgb[1] = x, rgb[2] = c; break;
    case 4: rgb[0] = x, rgb[2] = c; break;
    default: rgb[0] = c, rgb[2] = x; break;
    }
    *r = rgb[0] + m;
    *g = rgb[1] + m;
    *b = rgb[2] + m;
}

static void hsb_hsl(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int mode = px_clampi((int)lroundf(e->v[HB_MODE]), 0, 3);
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float a = px_unit(s[0]), b = px_unit(s[1]), c = px_unit(s[2]), o[3];
        switch (mode) {
        case 0: rgb_to_hsb(a, b, c, &o[0], &o[1], &o[2]); break;
        case 1: fx_rgb_to_hsl(a, b, c, &o[0], &o[1], &o[2]); break;
        case 2: hsb_to_rgb(a, b, c, &o[0], &o[1], &o[2]); break;
        default: fx_hsl_to_rgb(a, b, c, &o[0], &o[1], &o[2]); break;
        }
        for (int k = 0; k < 3; ++k) d[k] = px_byte(o[k]);
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_hsb_hsl = {
    .id = "hsb_hsl",
    .name = "HSB/HSL",
    .group = PX_FXG_OTHER,
    .run = hsb_hsl,
    .param_count = 1,
    .params = {{"mode", "Conversão", PX_PARAM_CHOICE, 0, 3, 0, 1, "", "RGB → HSB|RGB → HSL|HSB → RGB|HSL → RGB"}},
};

/* ---------------------------------------------------------------------------
 * Personalizado: convolução 5 × 5 com pesos inteiros, escala e deslocamento.
 * Conta inteira em níveis 0..255, borda repetida, alfa preservado.
 * ------------------------------------------------------------------------- */

enum { CU_SCALE = 25, CU_OFFSET = 26 };

static void custom(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    int k[25];
    for (int i = 0; i < 25; ++i) k[i] = (int)lroundf(px_clampf(e->v[i], -999.0f, 999.0f));
    const int scale = (int)lroundf(px_clampf(e->v[CU_SCALE], 1.0f, 9999.0f));
    const int offset = (int)lroundf(px_clampf(e->v[CU_OFFSET], -9999.0f, 9999.0f));
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            long long acc[3] = {0, 0, 0};
            for (int j = 0; j < 5; ++j) {
                int sy = px_clampi(y + j - 2, 0, h - 1);
                for (int i = 0; i < 5; ++i) {
                    int weight = k[j * 5 + i];
                    if (!weight) continue;
                    const uint8_t *p = px_raster_at(src, px_clampi(x + i - 2, 0, w - 1), sy);
                    for (int c = 0; c < 3; ++c) acc[c] += (long long)weight * p[c];
                }
            }
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                double v = (double)acc[c] / (double)scale + (double)offset;
                d[c] = (uint8_t)px_clampi((int)lround(px_clampf((float)v, -1.0f, 256.0f)), 0, 255);
            }
            d[3] = px_raster_at(src, x, y)[3];
        }
    }
}

#define CU_K(n, def) {"k" #n, "Peso " #n, PX_PARAM_INT, -999, 999, def, 1, "", NULL}

const PxEffectInfo px_fx_custom = {
    .id = "custom",
    .name = "Personalizado",
    .group = PX_FXG_OTHER,
    .run = custom,
    .layout = PX_FX_LAYOUT_KERNEL5,
    .param_count = 27,
    .params = {CU_K(0, 0),  CU_K(1, 0),  CU_K(2, 0),  CU_K(3, 0),  CU_K(4, 0),
               CU_K(5, 0),  CU_K(6, 0),  CU_K(7, 0),  CU_K(8, 0),  CU_K(9, 0),
               CU_K(10, 0), CU_K(11, 0), CU_K(12, 1), CU_K(13, 0), CU_K(14, 0),
               CU_K(15, 0), CU_K(16, 0), CU_K(17, 0), CU_K(18, 0), CU_K(19, 0),
               CU_K(20, 0), CU_K(21, 0), CU_K(22, 0), CU_K(23, 0), CU_K(24, 0),
               {"scale", "Escala", PX_PARAM_INT, 1, 9999, 1, 1, "", NULL},
               {"offset", "Deslocamento", PX_PARAM_INT, -9999, 9999, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Cores NTSC: em YIQ, a crominância é limitada para caber no sinal.
 * ------------------------------------------------------------------------- */

static void ntsc_colors(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float r = px_unit(s[0]), g = px_unit(s[1]), b = px_unit(s[2]);
        float y = 0.299f * r + 0.587f * g + 0.114f * b;
        float ci = 0.595716f * r - 0.274453f * g - 0.321263f * b;
        float cq = 0.211456f * r - 0.522591f * g + 0.311135f * b;
        float chroma = sqrtf(ci * ci + cq * cq), limit = px_maxf(0.0f, px_minf(1.2f - y, y + 0.2f));
        if (chroma <= limit) {
            memcpy(d, s, 4);
            continue;
        }
        float k = limit / chroma;
        ci *= k;
        cq *= k;
        d[0] = px_byte(y + 0.9563f * ci + 0.6210f * cq);
        d[1] = px_byte(y - 0.2721f * ci - 0.6474f * cq);
        d[2] = px_byte(y - 1.1070f * ci + 1.7046f * cq);
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_ntsc_colors = {
    .id = "ntsc_colors",
    .name = "Cores NTSC",
    .group = PX_FXG_VIDEO,
    .run = ntsc_colors,
};

/* ---------------------------------------------------------------------------
 * Desentrelaçar: some com as linhas de um campo e refaz por duplicação ou pela
 * média das vizinhas.
 * ------------------------------------------------------------------------- */

enum { DI_ELIMINATE, DI_CREATE };

static void deinterlace(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    const int parity = (int)lroundf(e->v[DI_ELIMINATE]) == 0 ? 1 : 0; /* 0: linhas ímpares (1, 3, …) */
    const bool interpolate = (int)lroundf(e->v[DI_CREATE]) == 1;
    fx_copy(src, dst);
    if (h < 2) return;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        if ((y & 1) != parity) continue;
        int above = y - 1 >= 0 ? y - 1 : y + 1, below = y + 1 < h ? y + 1 : y - 1;
        uint8_t *d = px_raster_at(dst, 0, y);
        if (!interpolate) {
            memcpy(d, px_raster_at(src, 0, above), (size_t)w * 4u);
            continue;
        }
        const uint8_t *a = px_raster_at(src, 0, above), *b = px_raster_at(src, 0, below);
        for (int x = 0; x < w; ++x) {
            const uint8_t *p = a + x * 4, *q = b + x * 4;
            int alpha = p[3] + q[3];
            for (int c = 0; c < 3; ++c)
                d[x * 4 + c] = alpha ? (uint8_t)((p[c] * p[3] + q[c] * q[3] + alpha / 2) / alpha) : 0;
            d[x * 4 + 3] = (uint8_t)((alpha + 1) / 2);
        }
    }
}

const PxEffectInfo px_fx_deinterlace = {
    .id = "deinterlace",
    .name = "Desentrelaçar",
    .group = PX_FXG_VIDEO,
    .run = deinterlace,
    .param_count = 2,
    .params = {{"eliminate", "Eliminar", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Linhas ímpares|Linhas pares"},
               {"create", "Criar novas por", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Duplicação|Interpolação"}},
};
