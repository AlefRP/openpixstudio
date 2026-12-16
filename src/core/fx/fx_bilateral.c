/*
 * fx_bilateral.c — suavização que preserva bordas (especificacao/22): Desfoque de
 * superfície, Desfoque inteligente, Reduzir ruído e Remover manchas.
 *
 * Filtro bilateral por partes lineares (Durand & Dorsey, 2002): para alguns
 * níveis de referência v_k, cada vizinho pesa f(|I − v_k|)·alfa e a média
 * ponderada numa janela quadrada sai de dois desfoques de caixa (numerador e
 * denominador). O resultado de cada pixel interpola linearmente as médias dos
 * dois níveis vizinhos do seu valor. Custo O(níveis · pixels), sem depender do raio.
 */
#include "fx_common.h"

#include "core/px_blur.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Bilateral de um plano (valores em níveis 0..255); alpha (0..1) pondera os vizinhos. */
static void bilateral_plane(const float *in, const float *alpha, float *out, int w, int h, int radius, float range,
                            bool step) {
    const size_t n = (size_t)w * (size_t)h;
    /* níveis igualmente espaçados de 0 a 255: as tendas de interpolação somam 1 */
    const int bins = (int)ceilf(255.0f / px_clampf(range * 0.5f, 8.0f, 64.0f)) + 1;
    const float spacing = 255.0f / (float)(bins - 1);
    float *num = px_malloc(n * sizeof(float)), *den = px_malloc(n * sizeof(float));
    memset(out, 0, n * sizeof(float));
    for (int k = 0; k < bins; ++k) {
        const float level = (float)k * spacing;
#pragma omp parallel for schedule(static)
        for (long long i = 0; i < (long long)n; ++i) {
            float d = fabsf(in[i] - level);
            float wgt = step ? (d < range ? 1.0f : 0.0f) : px_maxf(0.0f, 1.0f - d / range);
            wgt *= alpha[i];
            num[i] = wgt * in[i];
            den[i] = wgt;
        }
        px_blur_box(num, w, h, 1, radius);
        px_blur_box(den, w, h, 1, radius);
#pragma omp parallel for schedule(static)
        for (long long i = 0; i < (long long)n; ++i) {
            /* peso de interpolação do nível k para o valor deste pixel */
            float t = 1.0f - fabsf(in[i] - level) / spacing;
            if (t <= 0.0f) continue;
            float mean = den[i] > 1e-9f ? num[i] / den[i] : in[i];
            out[i] += t * mean;
        }
    }
    free(den);
    free(num);
}

void fx_bilateral(const PxRaster *src, PxRaster *dst, int radius, float range, bool step) {
    const int w = src->width, h = src->height;
    const size_t n = (size_t)w * (size_t)h;
    radius = px_clampi(radius, 1, 128);
    range = px_maxf(range, 1.0f);
    float *alpha = px_malloc(n * sizeof(float)), *in = px_malloc(n * sizeof(float)), *out = px_malloc(n * sizeof(float));
    for (size_t i = 0; i < n; ++i) alpha[i] = px_unit(src->data[i * 4 + 3]);
    for (size_t i = 0; i < n; ++i) dst->data[i * 4 + 3] = src->data[i * 4 + 3];
    for (int c = 0; c < 3; ++c) {
        for (size_t i = 0; i < n; ++i) in[i] = src->data[i * 4 + (size_t)c];
        bilateral_plane(in, alpha, out, w, h, radius, range, step);
        for (size_t i = 0; i < n; ++i) dst->data[i * 4 + (size_t)c] = (uint8_t)px_clampi((int)lroundf(out[i]), 0, 255);
    }
    free(out);
    free(in);
    free(alpha);
}

/* ---------------------------------------------------------------------------
 * Desfoque de superfície: peso de faixa em tenda.
 * ------------------------------------------------------------------------- */

enum { SB_RADIUS, SB_THRESHOLD };

static void surface_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    int radius = px_clampi((int)lroundf(e->v[SB_RADIUS]), 1, 100);
    float threshold = px_clampf(e->v[SB_THRESHOLD], 2.0f, 255.0f);
    fx_bilateral(src, dst, radius, 2.5f * threshold, false);
}

const PxEffectInfo px_fx_surface_blur = {
    .id = "surface_blur",
    .name = "Desfoque de superfície",
    .group = PX_FXG_BLUR,
    .run = surface_blur,
    .param_count = 2,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 100, 5, 1, "px", NULL},
               {"threshold", "Limiar", PX_PARAM_INT, 2, 255, 15, 1, "níveis", NULL}},
};

/* ---------------------------------------------------------------------------
 * Desfoque inteligente: só os vizinhos parecidos entram na média (degrau); os
 * modos de borda marcam, em branco, onde a imagem salta mais que o limiar.
 * ------------------------------------------------------------------------- */

enum { SM_RADIUS, SM_THRESHOLD, SM_MODE };

static void smart_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    int radius = px_clampi((int)lroundf(e->v[SM_RADIUS]), 1, 50);
    float threshold = px_clampf(e->v[SM_THRESHOLD], 1.0f, 100.0f);
    int mode = px_clampi((int)lroundf(e->v[SM_MODE]), 0, 2);
    if (mode == 0) {
        fx_bilateral(src, dst, radius, threshold, true);
        return;
    }
    /* bordas: o pixel difere de um vizinho de 4 em pelo menos `limiar` níveis num canal;
     * só o lado mais claro é marcado, para a linha ter um pixel */
    static const int nx[4] = {1, -1, 0, 0}, ny[4] = {0, 0, 1, -1};
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *d = px_raster_at(dst, x, y);
            int sum = s[0] + s[1] + s[2];
            bool edge = false;
            for (int k = 0; k < 4 && !edge; ++k) {
                const uint8_t *n = px_raster_at(src, px_clampi(x + nx[k], 0, w - 1), px_clampi(y + ny[k], 0, h - 1));
                int diff = 0;
                for (int c = 0; c < 3; ++c) diff = px_maxi(diff, abs((int)s[c] - (int)n[c]));
                edge = (float)diff >= threshold && sum >= n[0] + n[1] + n[2];
            }
            for (int c = 0; c < 3; ++c) d[c] = edge ? 255 : (mode == 1 ? 0 : s[c]);
            d[3] = s[3];
        }
    }
}

const PxEffectInfo px_fx_smart_blur = {
    .id = "smart_blur",
    .name = "Desfoque inteligente",
    .group = PX_FXG_BLUR,
    .run = smart_blur,
    .param_count = 3,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 50, 3, 1, "px", NULL},
               {"threshold", "Limiar", PX_PARAM_INT, 1, 100, 25, 1, "níveis", NULL},
               {"mode", "Modo", PX_PARAM_CHOICE, 0, 2, 0, 1, "", "Normal|Só bordas|Bordas sobrepostas"}},
};

/* ---------------------------------------------------------------------------
 * Reduzir ruído: luma pelo bilateral, crominância (YCbCr, BT.601) por desfoque
 * gaussiano ponderado pelo alfa e, no fim, nitidez leve na luma.
 * ------------------------------------------------------------------------- */

enum { RN_STRENGTH, RN_PRESERVE, RN_COLOR, RN_SHARPEN };

static void reduce_noise(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    const size_t n = (size_t)w * (size_t)h;
    const float strength = px_clampf(e->v[RN_STRENGTH], 0.0f, 10.0f);
    const float preserve = px_clampf(e->v[RN_PRESERVE], 0.0f, 100.0f) / 100.0f;
    const float color_sigma = px_clampf(e->v[RN_COLOR], 0.0f, 100.0f) / 20.0f;
    const float sharpen = px_clampf(e->v[RN_SHARPEN], 0.0f, 100.0f) / 100.0f;
    float *y = px_malloc(n * sizeof(float)), *cb = px_malloc(n * sizeof(float)), *cr = px_malloc(n * sizeof(float));
    float *alpha = px_malloc(n * sizeof(float));
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        float r = s[0], g = s[1], b = s[2];
        y[i] = 0.299f * r + 0.587f * g + 0.114f * b;
        cb[i] = (b - y[i]) * 0.564f;
        cr[i] = (r - y[i]) * 0.713f;
        alpha[i] = px_unit(s[3]);
    }
    if (strength > 0.0f) {
        float *smooth = px_malloc(n * sizeof(float));
        bilateral_plane(y, alpha, smooth, w, h, 2, 2.5f * (strength * 6.0f * (1.0f - preserve) + 2.0f), false);
        free(y);
        y = smooth;
    }
    if (color_sigma >= 0.1f) {
        float *wa = px_malloc(n * sizeof(float));
        for (size_t i = 0; i < n; ++i) {
            cb[i] *= alpha[i];
            cr[i] *= alpha[i];
            wa[i] = alpha[i];
        }
        fx_blur_plane(cb, w, h, color_sigma);
        fx_blur_plane(cr, w, h, color_sigma);
        fx_blur_plane(wa, w, h, color_sigma);
        for (size_t i = 0; i < n; ++i) {
            cb[i] = wa[i] > 1e-6f ? cb[i] / wa[i] : 0.0f;
            cr[i] = wa[i] > 1e-6f ? cr[i] / wa[i] : 0.0f;
        }
        free(wa);
    }
    if (sharpen > 0.0f) {
        float *soft = px_malloc(n * sizeof(float));
        memcpy(soft, y, n * sizeof(float));
        fx_blur_plane(soft, w, h, 1.0f);
        for (size_t i = 0; i < n; ++i) y[i] += sharpen * (y[i] - soft[i]);
        free(soft);
    }
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        uint8_t *d = dst->data + i * 4;
        float r = y[i] + 1.403f * cr[i], g = y[i] - 0.344f * cb[i] - 0.714f * cr[i], b = y[i] + 1.773f * cb[i];
        d[0] = (uint8_t)px_clampi((int)lroundf(r), 0, 255);
        d[1] = (uint8_t)px_clampi((int)lroundf(g), 0, 255);
        d[2] = (uint8_t)px_clampi((int)lroundf(b), 0, 255);
        d[3] = src->data[i * 4 + 3];
    }
    free(alpha);
    free(cr);
    free(cb);
    free(y);
}

const PxEffectInfo px_fx_reduce_noise = {
    .id = "reduce_noise",
    .name = "Reduzir ruído",
    .group = PX_FXG_NOISE,
    .run = reduce_noise,
    .starts_section = true,
    .param_count = 4,
    .params = {{"strength", "Intensidade", PX_PARAM_INT, 0, 10, 6, 1, "", NULL},
               {"preserve", "Preservar detalhes", PX_PARAM_INT, 0, 100, 60, 1, "%", NULL},
               {"color_noise", "Reduzir ruído de cor", PX_PARAM_INT, 0, 100, 45, 1, "%", NULL},
               {"sharpen", "Nitidez dos detalhes", PX_PARAM_INT, 0, 100, 25, 1, "%", NULL}},
};

/* ---------------------------------------------------------------------------
 * Remover manchas: superfície de raio 2 e limiar 20, sem parâmetros.
 * ------------------------------------------------------------------------- */

static void despeckle(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    fx_bilateral(src, dst, 2, 2.5f * 20.0f, false);
}

const PxEffectInfo px_fx_despeckle = {
    .id = "despeckle",
    .name = "Remover manchas",
    .group = PX_FXG_NOISE,
    .run = despeckle,
};
