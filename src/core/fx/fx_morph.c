/*
 * fx_morph.c — Mínimo e Máximo: cada pixel vira o menor (ou o maior) valor da sua
 * vizinhança quadrada. Mínimo engrossa as áreas escuras; Máximo, as claras.
 *
 * A janela quadrada é separável: uma passada nas linhas e outra nas colunas.
 * Cada passada usa uma fila que guarda só os candidatos ainda úteis, então o
 * custo por pixel não depende do raio.
 */
#include "fx_common.h"

#include <math.h>
#include <stdlib.h>

/*
 * Mínimo/máximo deslizante de `n` valores espaçados por `stride` bytes.
 * `queue` precisa de espaço para n índices. A janela de i é [i - r, i + r].
 */
static void slide(const uint8_t *in, int n, int stride, int r, bool want_max, uint8_t *out, int *queue) {
    int head = 0, tail = 0, next = 0;
    for (int i = 0; i < n; ++i) {
        int last = px_mini(i + r, n - 1);
        while (next <= last) {
            uint8_t v = in[(size_t)next * stride];
            /* quem está na fila e perde para o recém-chegado nunca mais será a resposta */
            while (tail > head) {
                uint8_t back = in[(size_t)queue[tail - 1] * stride];
                bool beaten = want_max ? v >= back : v <= back;
                if (!beaten) break;
                --tail;
            }
            queue[tail++] = next++;
        }
        while (queue[head] < i - r) ++head;
        out[(size_t)i * stride] = in[(size_t)queue[head] * stride];
    }
}

static void min_max(const PxRaster *src, PxRaster *dst, int radius, bool want_max) {
    const int w = src->width, h = src->height;
    PxRaster *tmp = px_raster_new(w, h);
#pragma omp parallel
    {
        int *queue = px_malloc((size_t)px_maxi(w, h) * sizeof(int));
#pragma omp for schedule(static)
        for (int y = 0; y < h; ++y)
            for (int c = 0; c < 4; ++c)
                slide(px_raster_at(src, 0, y) + c, w, 4, radius, want_max, px_raster_at(tmp, 0, y) + c, queue);
#pragma omp for schedule(static)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 4; ++c)
                slide(px_raster_at(tmp, x, 0) + c, h, w * 4, radius, want_max, px_raster_at(dst, x, 0) + c, queue);
        free(queue);
    }
    px_raster_release(tmp);
}

enum { MM_RADIUS };

static void minimum(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    min_max(src, dst, px_clampi((int)lroundf(e->v[MM_RADIUS]), 1, 100), false);
}

static void maximum(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    min_max(src, dst, px_clampi((int)lroundf(e->v[MM_RADIUS]), 1, 100), true);
}

const PxEffectInfo px_fx_minimum = {
    .id = "minimum",
    .name = "Mínimo",
    .group = PX_FXG_OTHER,
    .run = minimum,
    .param_count = 1,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 100, 1, 1, "px", NULL}},
};

const PxEffectInfo px_fx_maximum = {
    .id = "maximum",
    .name = "Máximo",
    .group = PX_FXG_OTHER,
    .run = maximum,
    .param_count = 1,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 100, 1, 1, "px", NULL}},
};
