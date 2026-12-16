/* fx_noise.c — ruído: acrescentar (granulação) e remover (mediana). */
#include "fx_common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Adicionar ruído. O sorteio depende só de (x, y, semente): a prévia não "ferve".
 * ------------------------------------------------------------------------- */

enum { NO_AMOUNT, NO_DISTRIBUTION, NO_MONOCHROME };

/* Número com distribuição normal padrão a partir de dois uniformes (Box–Muller). */
static float gaussian_noise(int x, int y, uint32_t seed) {
    float u1 = px_maxf(px_noise01(x, y, seed), 1e-7f);
    float u2 = px_noise01(x, y, seed ^ 0x9e3779b9u);
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * (float)M_PI * u2);
}

static void add_noise(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float amount = px_clampf(e->v[NO_AMOUNT], 0.0f, 100.0f) / 100.0f;
    bool gaussian = e->v[NO_DISTRIBUTION] != 0.0f;
    bool monochrome = e->v[NO_MONOCHROME] != 0.0f;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                uint32_t seed = e->seed * 7919u + (monochrome ? 0u : (uint32_t)c * 104729u);
                float n = gaussian ? gaussian_noise(x, y, seed) * amount * 0.25f
                                   : (px_noise01(x, y, seed) - 0.5f) * amount;
                d[c] = px_byte(px_unit(s[c]) + n);
            }
            d[3] = s[3];
        }
    }
}

const PxEffectInfo px_fx_add_noise = {
    .id = "add_noise",
    .name = "Adicionar ruído",
    .group = PX_FXG_NOISE,
    .run = add_noise,
    .param_count = 3,
    .params = {{"amount", "Intensidade", PX_PARAM_FLOAT, 0, 100, 10, 0.5f, "%", NULL},
               {"distribution", "Distribuição", PX_PARAM_CHOICE, 0, 1, 1, 1, "", "Uniforme|Gaussiana"},
               {"monochrome", "Monocromático", PX_PARAM_BOOL, 0, 1, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Mediana: cada pixel vira o valor do meio da sua vizinhança. Remove pontos
 * isolados sem borrar as bordas.
 *
 * Algoritmo de Huang: um histograma da janela é atualizado ao andar um pixel
 * (sai uma coluna, entra outra), e a mediana é ajustada a partir da anterior.
 * ------------------------------------------------------------------------- */

enum { MD_RADIUS };

typedef struct MedianWindow {
    int hist[256];
    int median; /* valor atual da mediana */
    int below;  /* quantos valores da janela são menores que `median` */
} MedianWindow;

static inline void window_add(MedianWindow *w, uint8_t v) {
    w->hist[v]++;
    if (v < w->median) w->below++;
}

static inline void window_remove(MedianWindow *w, uint8_t v) {
    w->hist[v]--;
    if (v < w->median) w->below--;
}

/* Reposiciona a mediana: é o valor que tem exatamente `target` valores abaixo dele. */
static inline void window_settle(MedianWindow *w, int target) {
    while (w->below > target) {
        w->median--;
        w->below -= w->hist[w->median];
    }
    while (w->below + w->hist[w->median] <= target) {
        w->below += w->hist[w->median];
        w->median++;
    }
}

/* Mediana por canal numa janela (2r + 1)²; o alfa é copiado. */
static void median_filter(const PxRaster *src, PxRaster *dst, int r) {
    const int w = src->width, h = src->height;
    const int side = 2 * r + 1;
    const int target = side * side / 2;
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < h; ++y) {
        MedianWindow win[3];
        memset(win, 0, sizeof win);
        /* janela inicial, centrada em x = 0 */
        for (int dy = -r; dy <= r; ++dy) {
            int sy = px_clampi(y + dy, 0, h - 1);
            for (int dx = -r; dx <= r; ++dx) {
                const uint8_t *p = px_raster_at(src, px_clampi(dx, 0, w - 1), sy);
                for (int c = 0; c < 3; ++c) window_add(&win[c], p[c]);
            }
        }
        for (int x = 0; x < w; ++x) {
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                window_settle(&win[c], target);
                d[c] = (uint8_t)win[c].median;
            }
            d[3] = px_raster_at(src, x, y)[3];
            if (x + 1 == w) break;
            int out_x = px_clampi(x - r, 0, w - 1), in_x = px_clampi(x + r + 1, 0, w - 1);
            for (int dy = -r; dy <= r; ++dy) {
                int sy = px_clampi(y + dy, 0, h - 1);
                const uint8_t *leaving = px_raster_at(src, out_x, sy);
                const uint8_t *entering = px_raster_at(src, in_x, sy);
                for (int c = 0; c < 3; ++c) {
                    window_remove(&win[c], leaving[c]);
                    window_add(&win[c], entering[c]);
                }
            }
        }
    }
}

static void median(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    median_filter(src, dst, px_clampi((int)lroundf(e->v[MD_RADIUS]), 1, 25));
}

const PxEffectInfo px_fx_median = {
    .id = "median",
    .name = "Mediana",
    .group = PX_FXG_NOISE,
    .run = median,
    .param_count = 1,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 25, 1, 1, "px", NULL}},
};

/* ---------------------------------------------------------------------------
 * Poeira e riscos (especificacao/22): a mediana só substitui o pixel que difere
 * dela mais que o limiar — pontos e riscos somem, a textura fica.
 * ------------------------------------------------------------------------- */

enum { DS_RADIUS, DS_THRESHOLD };

static void dust_scratches(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int radius = px_clampi((int)lroundf(e->v[DS_RADIUS]), 1, 50);
    const int threshold = px_clampi((int)lroundf(e->v[DS_THRESHOLD]), 0, 255);
    median_filter(src, dst, radius);
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        for (int c = 0; c < 3; ++c)
            if (abs((int)s[c] - (int)d[c]) <= threshold) d[c] = s[c];
    }
}

const PxEffectInfo px_fx_dust_scratches = {
    .id = "dust_scratches",
    .name = "Poeira e riscos",
    .group = PX_FXG_NOISE,
    .run = dust_scratches,
    .param_count = 2,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 50, 1, 1, "px", NULL},
               {"threshold", "Limiar", PX_PARAM_INT, 0, 255, 0, 1, "níveis", NULL}},
};
