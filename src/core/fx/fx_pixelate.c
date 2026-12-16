/*
 * fx_pixelate.c — pixelização além do Mosaico (especificacao/22): Meio-tom em
 * cores, Cristalizar, Faceta, Fragmento, Meia-tinta e Pontilhar.
 *
 * As células sorteadas (Cristalizar, Pontilhar) usam fx_cell_seed: uma semente
 * por célula de uma grade, sorteada por posição — a prévia não "ferve".
 */
#include "fx_common.h"

#include "core/px_blur.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Meio-tom em cores: por canal, uma grade girada de pontos cuja área acompanha
 * o valor médio da célula.
 * ------------------------------------------------------------------------- */

enum { HT_RADIUS, HT_ANGLE1, HT_ANGLE2, HT_ANGLE3 };

static void color_halftone(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    const float radius = px_clampf(e->v[HT_RADIUS], 4.0f, 127.0f), cell = 2.0f * radius;
    float *soft = fx_to_premultiplied(src); /* média da célula: desfoque de caixa de meia célula */
    px_blur_box(soft, w, h, 4, px_maxi(1, (int)lroundf(radius * 0.5f)));
    for (int c = 0; c < 3; ++c) {
        const float angle = e->v[HT_ANGLE1 + c] * (float)M_PI / 180.0f, ca = cosf(angle), sa = sinf(angle);
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float px = (float)x + 0.5f, py = (float)y + 0.5f;
                float u = px * ca + py * sa, v = -px * sa + py * ca;
                int iu = (int)floorf(u / cell), iv = (int)floorf(v / cell);
                float coverage = 0.0f;
                for (int j = -1; j <= 1 && coverage < 1.0f; ++j)
                    for (int i = -1; i <= 1; ++i) {
                        float cu = ((float)(iu + i) + 0.5f) * cell, cv = ((float)(iv + j) + 0.5f) * cell;
                        float sx = cu * ca - cv * sa, sy = cu * sa + cv * ca; /* centro em coordenadas da imagem */
                        float sample[4];
                        fx_sample(soft, w, h, sx, sy, FX_EDGE_CLAMP, sample);
                        float value = sample[3] > 1e-6f ? px_clamp01(sample[c] / sample[3]) : 0.0f;
                        /* raio cheio = meia diagonal + meio pixel: o branco cobre a célula toda;
                         * pontos menores que um pixel perdem força em vez de virar meio-tom cinza */
                        float dot = (0.7071f * cell + 0.5f) * sqrtf(value);
                        float d = sqrtf((u - cu) * (u - cu) + (v - cv) * (v - cv));
                        coverage = px_maxf(coverage, px_clamp01(dot - d + 0.5f) * px_clamp01(2.0f * dot));
                    }
                uint8_t *o = px_raster_at(dst, x, y);
                o[c] = px_byte(coverage);
                if (c == 0) o[3] = px_raster_at(src, x, y)[3];
            }
        }
    }
    free(soft);
}

const PxEffectInfo px_fx_color_halftone = {
    .id = "color_halftone",
    .name = "Meio-tom em cores",
    .group = PX_FXG_PIXELATE,
    .run = color_halftone,
    .param_count = 4,
    .params = {{"radius", "Raio máximo", PX_PARAM_INT, 4, 127, 8, 1, "px", NULL},
               {"angle1", "Ângulo do canal 1", PX_PARAM_ANGLE, 0, 360, 108, 1, "°", NULL},
               {"angle2", "Ângulo do canal 2", PX_PARAM_ANGLE, 0, 360, 162, 1, "°", NULL},
               {"angle3", "Ângulo do canal 3", PX_PARAM_ANGLE, 0, 360, 90, 1, "°", NULL}},
};

/* ---------------------------------------------------------------------------
 * Células de Voronoi: cada pixel pertence à semente mais próxima entre as das
 * nove células da grade em volta dele.
 * ------------------------------------------------------------------------- */

typedef struct Cells {
    float size;
    int columns, rows;
    uint32_t seed;
} Cells;

static Cells cells_for(int w, int h, float size, uint32_t seed) {
    Cells c = {size, (int)ceilf((float)w / size), (int)ceilf((float)h / size), seed};
    return c;
}

/* Índice da célula cuja semente é a mais próxima de (x, y); *d2 = distância². */
static int nearest_cell(const Cells *c, float x, float y, float *d2) {
    int ci = (int)floorf(x / c->size), cj = (int)floorf(y / c->size), best = -1;
    float best_d = 1e30f;
    for (int j = cj - 1; j <= cj + 1; ++j) {
        if (j < 0 || j >= c->rows) continue;
        for (int i = ci - 1; i <= ci + 1; ++i) {
            if (i < 0 || i >= c->columns) continue;
            float sx, sy;
            fx_cell_seed(i, j, c->size, c->seed, &sx, &sy);
            float d = (sx - x) * (sx - x) + (sy - y) * (sy - y);
            if (d < best_d) {
                best_d = d;
                best = j * c->columns + i;
            }
        }
    }
    if (d2) *d2 = best_d;
    return best;
}

enum { CR_SIZE };

static void crystallize(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    Cells cells = cells_for(w, h, px_clampf(e->v[CR_SIZE], 3.0f, 300.0f), e->seed * 2654435761u + 17u);
    size_t n = (size_t)w * (size_t)h, count = (size_t)cells.columns * (size_t)cells.rows;
    int *label = px_malloc(n * sizeof(int));
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            label[(size_t)y * w + x] = nearest_cell(&cells, (float)x + 0.5f, (float)y + 0.5f, NULL);
    double *sum = calloc(count * 5u, sizeof(double)); /* r·a, g·a, b·a, a, pixels */
    if (!sum) px_malloc(SIZE_MAX); /* encerra com a mensagem de falta de memória */
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *s = src->data + i * 4;
        double *acc = sum + (size_t)label[i] * 5u;
        for (int c = 0; c < 3; ++c) acc[c] += (double)s[c] * s[3];
        acc[3] += s[3];
        acc[4] += 1.0;
    }
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const double *acc = sum + (size_t)label[i] * 5u;
        uint8_t *d = dst->data + i * 4;
        for (int c = 0; c < 3; ++c) d[c] = acc[3] > 0.0 ? (uint8_t)(acc[c] / acc[3] + 0.5) : 0;
        d[3] = (uint8_t)(acc[3] / acc[4] + 0.5);
    }
    free(sum);
    free(label);
}

const PxEffectInfo px_fx_crystallize = {
    .id = "crystallize",
    .name = "Cristalizar",
    .group = PX_FXG_PIXELATE,
    .run = crystallize,
    .param_count = 1,
    .params = {{"size", "Tamanho da célula", PX_PARAM_INT, 3, 300, 10, 1, "px", NULL}},
};

/* ---------------------------------------------------------------------------
 * Faceta: filtro de Kuwahara de raio 2 — de quatro quadrados 3 × 3 em volta do
 * pixel, fica a média do mais uniforme (menor variância da luma).
 * ------------------------------------------------------------------------- */

static void facet(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    const int w = src->width, h = src->height;
    static const int origin[4][2] = {{-2, -2}, {0, -2}, {-2, 0}, {0, 0}};
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float best_var = 1e30f, best[3] = {0, 0, 0};
            for (int q = 0; q < 4; ++q) {
                float mean[3] = {0, 0, 0}, l1 = 0.0f, l2 = 0.0f;
                for (int dy = 0; dy < 3; ++dy)
                    for (int dx = 0; dx < 3; ++dx) {
                        const uint8_t *p = px_raster_at(src, px_clampi(x + origin[q][0] + dx, 0, w - 1),
                                                        px_clampi(y + origin[q][1] + dy, 0, h - 1));
                        float l = fx_luma(p);
                        l1 += l;
                        l2 += l * l;
                        for (int c = 0; c < 3; ++c) mean[c] += p[c];
                    }
                float var = l2 / 9.0f - (l1 / 9.0f) * (l1 / 9.0f);
                if (var < best_var) {
                    best_var = var;
                    for (int c = 0; c < 3; ++c) best[c] = mean[c] / 9.0f;
                }
            }
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) d[c] = (uint8_t)px_clampi((int)lroundf(best[c]), 0, 255);
            d[3] = px_raster_at(src, x, y)[3];
        }
    }
}

const PxEffectInfo px_fx_facet = {
    .id = "facet",
    .name = "Faceta",
    .group = PX_FXG_PIXELATE,
    .run = facet,
};

/* ---------------------------------------------------------------------------
 * Fragmento: média de quatro cópias deslocadas 4 px nas diagonais.
 * ------------------------------------------------------------------------- */

static void fragment(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    const int w = src->width, h = src->height;
    static const int offset[4][2] = {{-4, -4}, {4, -4}, {-4, 4}, {4, 4}};
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float acc[4] = {0, 0, 0, 0};
            for (int k = 0; k < 4; ++k) {
                const uint8_t *p =
                    px_raster_at(src, px_clampi(x + offset[k][0], 0, w - 1), px_clampi(y + offset[k][1], 0, h - 1));
                float a = px_unit(p[3]);
                for (int c = 0; c < 3; ++c) acc[c] += px_unit(p[c]) * a;
                acc[3] += a;
            }
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) d[c] = acc[3] > 1e-6f ? px_byte(acc[c] / acc[3]) : 0;
            d[3] = px_byte(acc[3] / 4.0f);
        }
    }
}

const PxEffectInfo px_fx_fragment = {
    .id = "fragment",
    .name = "Fragmento",
    .group = PX_FXG_PIXELATE,
    .run = fragment,
};

/* ---------------------------------------------------------------------------
 * Meia-tinta: cada canal vira 0 ou 255 contra um limiar sorteado por posição;
 * o tipo escolhe o grão (pontos), o alongamento horizontal (linhas) ou na
 * diagonal (traços).
 * ------------------------------------------------------------------------- */

enum { MZ_TYPE };

static float mezzotint_threshold(int type, int x, int y, uint32_t seed) {
    static const float line_length[3] = {4.0f, 8.0f, 16.0f}, stroke_length[3] = {3.0f, 6.0f, 12.0f};
    switch (type) {
    case 0: return px_noise01(x, y, seed);                              /* pontos finos */
    case 1: return fx_value_noise((float)x * 0.5f, (float)y * 0.5f, seed); /* médios */
    case 2: return px_noise01(x >> 1, y >> 1, seed);                    /* granulados */
    case 3: return fx_value_noise((float)x * 0.25f, (float)y * 0.25f, seed); /* grossos */
    case 4:
    case 5:
    case 6: return fx_value_noise((float)x / line_length[type - 4], (float)y, seed);
    default: { /* traços: o mesmo alongamento, na diagonal */
        float u = ((float)x + (float)y) * 0.7071f, v = ((float)y - (float)x) * 0.7071f;
        return fx_value_noise(u / stroke_length[px_clampi(type - 7, 0, 2)], v, seed);
    }
    }
}

static void mezzotint(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int type = px_clampi((int)lroundf(e->v[MZ_TYPE]), 0, 9);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y)
        for (int x = 0; x < src->width; ++x) {
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c)
                d[c] = px_unit(s[c]) > mezzotint_threshold(type, x, y, e->seed * 7919u + (uint32_t)c * 104729u) ? 255 : 0;
            d[3] = s[3];
        }
}

const PxEffectInfo px_fx_mezzotint = {
    .id = "mezzotint",
    .name = "Meia-tinta",
    .group = PX_FXG_PIXELATE,
    .run = mezzotint,
    .param_count = 1,
    .params = {{"type", "Tipo", PX_PARAM_CHOICE, 0, 9, 0, 1, "",
                "Pontos finos|Pontos médios|Pontos granulados|Pontos grossos|Linhas curtas|Linhas médias|"
                "Linhas longas|Traços curtos|Traços médios|Traços longos"}},
};

/* ---------------------------------------------------------------------------
 * Pontilhar: um ponto redondo em cada semente, com a cor da imagem ali; entre os
 * pontos fica a cor de fundo. O alfa de cada pixel não muda.
 * ------------------------------------------------------------------------- */

enum { PT_SIZE };

static void pointillize(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    Cells cells = cells_for(w, h, px_clampf(e->v[PT_SIZE], 3.0f, 300.0f), e->seed * 2246822519u + 5u);
    const float bg[3] = {px_unit(e->bg.r), px_unit(e->bg.g), px_unit(e->bg.b)};
    float *buf = fx_to_premultiplied(src);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            int ci = (int)floorf(px / cells.size), cj = (int)floorf(py / cells.size);
            float color[3] = {bg[0], bg[1], bg[2]}, best = 0.0f;
            for (int j = cj - 1; j <= cj + 1; ++j) {
                if (j < 0 || j >= cells.rows) continue;
                for (int i = ci - 1; i <= ci + 1; ++i) {
                    if (i < 0 || i >= cells.columns) continue;
                    float sx, sy;
                    fx_cell_seed(i, j, cells.size, cells.seed, &sx, &sy);
                    float radius = cells.size * (0.55f + 0.2f * px_noise01(i, j, cells.seed ^ 0x2545f491u));
                    float coverage = px_clamp01(radius - sqrtf((sx - px) * (sx - px) + (sy - py) * (sy - py)) + 0.5f);
                    if (coverage <= best) continue;
                    float sample[4];
                    fx_sample(buf, w, h, sx, sy, FX_EDGE_CLAMP, sample);
                    for (int c = 0; c < 3; ++c) {
                        float dot = sample[3] > 1e-6f ? sample[c] / sample[3] : bg[c];
                        color[c] = bg[c] + (dot - bg[c]) * coverage;
                    }
                    best = coverage;
                }
            }
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) d[c] = px_byte(color[c]);
            d[3] = px_raster_at(src, x, y)[3];
        }
    }
    free(buf);
}

const PxEffectInfo px_fx_pointillize = {
    .id = "pointillize",
    .name = "Pontilhar",
    .group = PX_FXG_PIXELATE,
    .run = pointillize,
    .uses_colors = true,
    .param_count = 1,
    .params = {{"size", "Tamanho da célula", PX_PARAM_INT, 3, 300, 5, 1, "px", NULL}},
};
