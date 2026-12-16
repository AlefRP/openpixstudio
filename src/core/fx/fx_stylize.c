/* fx_stylize.c — pixelizar e filtros de estilo: bordas, entalhe, brilho difuso, pintura a óleo, vinheta. */
#include "fx_common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static inline float channel_at(const PxRaster *r, int x, int y, int c) {
    x = px_clampi(x, 0, r->width - 1);
    y = px_clampi(y, 0, r->height - 1);
    return px_unit(px_raster_at(r, x, y)[c]);
}

static inline float luma_at(const PxRaster *r, int x, int y) {
    x = px_clampi(x, 0, r->width - 1);
    y = px_clampi(y, 0, r->height - 1);
    return fx_luma(px_raster_at(r, x, y));
}

/* ---------------------------------------------------------------------------
 * Pixelizar: cada célula recebe a média dos seus pixels (ponderada pelo alfa).
 * ------------------------------------------------------------------------- */

enum { PX_CELL };

static void pixelate(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    int cell = px_clampi((int)lroundf(e->v[PX_CELL]), 2, 200);
    int cols = (src->width + cell - 1) / cell, rows = (src->height + cell - 1) / cell;
#pragma omp parallel for schedule(dynamic, 1)
    for (int cy = 0; cy < rows; ++cy) {
        for (int cx = 0; cx < cols; ++cx) {
            PxRect r = px_rect_intersect(px_rect(cx * cell, cy * cell, cell, cell),
                                         px_rect(0, 0, src->width, src->height));
            float acc[4] = {0, 0, 0, 0};
            for (int y = r.y; y < r.y + r.h; ++y)
                for (int x = r.x; x < r.x + r.w; ++x) {
                    const uint8_t *p = px_raster_at(src, x, y);
                    float a = px_unit(p[3]);
                    acc[0] += px_unit(p[0]) * a;
                    acc[1] += px_unit(p[1]) * a;
                    acc[2] += px_unit(p[2]) * a;
                    acc[3] += a;
                }
            float count = (float)(r.w * r.h);
            uint8_t px[4] = {0, 0, 0, 0};
            if (acc[3] > 1e-6f)
                for (int c = 0; c < 3; ++c) px[c] = px_byte(acc[c] / acc[3]);
            px[3] = px_byte(acc[3] / count);
            for (int y = r.y; y < r.y + r.h; ++y)
                for (int x = r.x; x < r.x + r.w; ++x) memcpy(px_raster_at(dst, x, y), px, 4);
        }
    }
}

const PxEffectInfo px_fx_pixelate = {
    .id = "pixelate",
    .name = "Pixelizar",
    .group = PX_FXG_PIXELATE,
    .run = pixelate,
    .param_count = 1,
    .params = {{"cell", "Tamanho da célula", PX_PARAM_INT, 2, 200, 8, 1, "px", NULL}},
};

/* ---------------------------------------------------------------------------
 * Encontrar bordas (operador de Sobel): bordas escuras sobre fundo claro.
 * ------------------------------------------------------------------------- */

static void find_edges(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                float gx = -channel_at(src, x - 1, y - 1, c) - 2 * channel_at(src, x - 1, y, c) -
                           channel_at(src, x - 1, y + 1, c) + channel_at(src, x + 1, y - 1, c) +
                           2 * channel_at(src, x + 1, y, c) + channel_at(src, x + 1, y + 1, c);
                float gy = -channel_at(src, x - 1, y - 1, c) - 2 * channel_at(src, x, y - 1, c) -
                           channel_at(src, x + 1, y - 1, c) + channel_at(src, x - 1, y + 1, c) +
                           2 * channel_at(src, x, y + 1, c) + channel_at(src, x + 1, y + 1, c);
                d[c] = px_byte(1.0f - sqrtf(gx * gx + gy * gy) / 4.0f);
            }
            d[3] = px_raster_at(src, x, y)[3];
        }
    }
}

const PxEffectInfo px_fx_find_edges = {
    .id = "find_edges",
    .name = "Encontrar bordas",
    .group = PX_FXG_STYLIZE,
    .run = find_edges,
};

/* ---------------------------------------------------------------------------
 * Entalhe: relevo em cinza, iluminado a partir de um ângulo.
 * ------------------------------------------------------------------------- */

enum { EM_ANGLE, EM_HEIGHT, EM_AMOUNT };

static void emboss(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float a = e->v[EM_ANGLE] * (float)M_PI / 180.0f;
    float h = px_clampf(e->v[EM_HEIGHT], 1.0f, 10.0f);
    int dx = (int)lroundf(cosf(a) * h), dy = (int)lroundf(-sinf(a) * h);
    float amount = px_clampf(e->v[EM_AMOUNT], 1.0f, 500.0f) / 100.0f;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            float diff = luma_at(src, x + dx, y + dy) - luma_at(src, x - dx, y - dy);
            uint8_t v = px_byte(0.5f + diff * amount);
            uint8_t *d = px_raster_at(dst, x, y);
            d[0] = d[1] = d[2] = v;
            d[3] = px_raster_at(src, x, y)[3];
        }
    }
}

const PxEffectInfo px_fx_emboss = {
    .id = "emboss",
    .name = "Entalhe",
    .group = PX_FXG_STYLIZE,
    .run = emboss,
    .param_count = 3,
    .params = {{"angle", "Ângulo", PX_PARAM_ANGLE, 0, 360, 135, 1, "°", NULL},
               {"height", "Altura", PX_PARAM_INT, 1, 10, 2, 1, "px", NULL},
               {"amount", "Intensidade", PX_PARAM_INT, 1, 500, 100, 1, "%", NULL}},
};

/* ---------------------------------------------------------------------------
 * Brilho difuso: as áreas claras são desfocadas e somadas de volta (modo Tela),
 * como a luz que "vaza" numa lente.
 * ------------------------------------------------------------------------- */

enum { GL_RADIUS, GL_AMOUNT, GL_THRESHOLD };

static void glow(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float limit = px_clampf(e->v[GL_THRESHOLD], 0.0f, 254.0f) / 255.0f;
    float amount = px_clampf(e->v[GL_AMOUNT], 0.0f, 100.0f) / 100.0f;
    PxRaster *bright = px_raster_new(src->width, src->height);
    PxRaster *halo = px_raster_new(src->width, src->height);
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *b = bright->data + i * 4;
        float keep = px_clamp01((fx_luma(s) - limit) / (1.0f - limit)); /* só o que passa do limiar */
        for (int c = 0; c < 3; ++c) b[c] = px_byte(px_unit(s[c]) * keep);
        b[3] = s[3];
    }
    px_gaussian_blur(bright, halo, e->v[GL_RADIUS]);
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4, *g = halo->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        for (int c = 0; c < 3; ++c) d[c] = px_byte(1.0f - (1.0f - px_unit(s[c])) * (1.0f - px_unit(g[c]) * amount));
        d[3] = s[3];
    }
    px_raster_release(bright);
    px_raster_release(halo);
}

const PxEffectInfo px_fx_glow = {
    .id = "glow",
    .name = "Brilho difuso",
    .group = PX_FXG_STYLIZE,
    .run = glow,
    .param_count = 3,
    .params = {{"radius", "Raio", PX_PARAM_FLOAT, 1, 100, 12, 0.5f, "px", NULL},
               {"amount", "Intensidade", PX_PARAM_INT, 0, 100, 60, 1, "%", NULL},
               {"threshold", "Limiar", PX_PARAM_INT, 0, 254, 110, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Pintura a óleo (filtro de Kuwahara): para cada pixel, olha os quatro
 * quadrantes ao redor e fica com a cor média do mais uniforme. Achata as
 * texturas em manchas e mantém as bordas.
 * ------------------------------------------------------------------------- */

enum { OP_RADIUS };

static void oil_paint(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    const int r = px_clampi((int)lroundf(e->v[OP_RADIUS]), 1, 8);
    const float count = (float)((r + 1) * (r + 1));
#pragma omp parallel for schedule(dynamic, 4)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float best_variance = 1e30f, best[3] = {0, 0, 0};
            for (int q = 0; q < 4; ++q) {
                int x0 = (q & 1) ? x : x - r, y0 = (q & 2) ? y : y - r;
                float sum[3] = {0, 0, 0}, sum_l = 0.0f, sum_l2 = 0.0f;
                for (int yy = y0; yy <= y0 + r; ++yy) {
                    int sy = px_clampi(yy, 0, h - 1);
                    for (int xx = x0; xx <= x0 + r; ++xx) {
                        const uint8_t *p = px_raster_at(src, px_clampi(xx, 0, w - 1), sy);
                        float l = fx_luma(p);
                        sum[0] += (float)p[0];
                        sum[1] += (float)p[1];
                        sum[2] += (float)p[2];
                        sum_l += l;
                        sum_l2 += l * l;
                    }
                }
                float mean = sum_l / count;
                float variance = sum_l2 / count - mean * mean;
                if (variance < best_variance) {
                    best_variance = variance;
                    for (int c = 0; c < 3; ++c) best[c] = sum[c] / count;
                }
            }
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) d[c] = (uint8_t)(best[c] + 0.5f);
            d[3] = px_raster_at(src, x, y)[3];
        }
    }
}

const PxEffectInfo px_fx_oil_paint = {
    .id = "oil_paint",
    .name = "Pintura a óleo",
    .group = PX_FXG_STYLIZE,
    .run = oil_paint,
    .param_count = 1,
    .params = {{"radius", "Tamanho da pincelada", PX_PARAM_INT, 1, 8, 3, 1, "px", NULL}},
};

/* ---------------------------------------------------------------------------
 * Vinheta: escurece (ou clareia) os cantos, levando o olhar para o centro.
 * ------------------------------------------------------------------------- */

enum { VG_AMOUNT, VG_MIDPOINT, VG_FEATHER };

static void vignette(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    float amount = px_clampf(e->v[VG_AMOUNT], -100.0f, 100.0f) / 100.0f;
    float mid = px_clampf(e->v[VG_MIDPOINT], 0.0f, 100.0f) / 100.0f;
    float feather = px_clampf(e->v[VG_FEATHER], 0.0f, 100.0f) / 100.0f;
    float edge0 = mid - feather * 0.5f, edge1 = mid + feather * 0.5f;
    float cx = (float)w * 0.5f, cy = (float)h * 0.5f;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float dx = ((float)x + 0.5f - cx) / cx, dy = ((float)y + 0.5f - cy) / cy;
            float dist = sqrtf(dx * dx + dy * dy) * 0.70710678f; /* 0 no centro, 1 no canto */
            float t = edge1 > edge0 ? px_clamp01((dist - edge0) / (edge1 - edge0)) : (dist >= mid ? 1.0f : 0.0f);
            t = t * t * (3.0f - 2.0f * t); /* transição suave */
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                float v = px_unit(s[c]);
                v = amount < 0.0f ? v * (1.0f + amount * t) : v + (1.0f - v) * amount * t;
                d[c] = px_byte(v);
            }
            d[3] = s[3];
        }
    }
}

const PxEffectInfo px_fx_vignette = {
    .id = "vignette",
    .name = "Vinheta",
    .group = PX_FXG_STYLIZE,
    .run = vignette,
    .param_count = 3,
    .params = {{"amount", "Intensidade (− escurece, + clareia)", PX_PARAM_INT, -100, 100, -60, 1, "", NULL},
               {"midpoint", "Ponto médio", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"feather", "Suavidade", PX_PARAM_INT, 0, 100, 60, 1, "%", NULL}},
};

/* ---------------------------------------------------------------------------
 * Leva 4 (especificacao/22): Difusão, Traçar contorno e Vento.
 * ------------------------------------------------------------------------- */

enum { DF_MODE };

static int color_distance(const uint8_t *a, const uint8_t *b) {
    return abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]) + abs(a[3] - b[3]);
}

static void diffuse(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height, mode = px_clampi((int)lroundf(e->v[DF_MODE]), 0, 3);
    const uint32_t seed = e->seed * 2654435761u + 911u;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t *s = px_raster_at(src, x, y), *pick = s;
            if (mode == 3) { /* anisotrópico: o vizinho mais parecido */
                int best = 1 << 30;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!dx && !dy) continue;
                        const uint8_t *n = px_raster_at(src, px_clampi(x + dx, 0, w - 1), px_clampi(y + dy, 0, h - 1));
                        int d = color_distance(s, n);
                        if (d < best) {
                            best = d;
                            pick = n;
                        }
                    }
            } else {
                uint32_t r = px_hash3((uint32_t)x, (uint32_t)y, seed) % 9u;
                const uint8_t *n =
                    px_raster_at(src, px_clampi(x + (int)(r % 3u) - 1, 0, w - 1), px_clampi(y + (int)(r / 3u) - 1, 0, h - 1));
                float ln = fx_luma(n), ls = fx_luma(s);
                if (mode == 0 || (mode == 1 && ln < ls) || (mode == 2 && ln > ls)) pick = n;
            }
            memcpy(px_raster_at(dst, x, y), pick, 4);
        }
    }
}

const PxEffectInfo px_fx_diffuse = {
    .id = "diffuse",
    .name = "Difusão",
    .group = PX_FXG_STYLIZE,
    .run = diffuse,
    .param_count = 1,
    .params = {{"mode", "Modo", PX_PARAM_CHOICE, 0, 3, 0, 1, "", "Normal|Só escurecer|Só clarear|Anisotrópico"}},
};

/* Traçar contorno: por canal, linha escura na fronteira do nível. */
enum { TC_LEVEL, TC_EDGE };

static void trace_contour(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height, level = px_clampi((int)lroundf(e->v[TC_LEVEL]), 0, 255);
    const bool upper = (int)lroundf(e->v[TC_EDGE]) == 1;
    static const int nx[4] = {1, -1, 0, 0}, ny[4] = {0, 0, 1, -1};
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t *s = px_raster_at(src, x, y);
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                bool side = upper ? s[c] >= level : s[c] < level, edge = false;
                for (int k = 0; k < 4 && side && !edge; ++k) {
                    const uint8_t *n = px_raster_at(src, px_clampi(x + nx[k], 0, w - 1), px_clampi(y + ny[k], 0, h - 1));
                    edge = upper ? n[c] < level : n[c] >= level;
                }
                d[c] = edge ? 0 : 255;
            }
            d[3] = s[3];
        }
    }
}

const PxEffectInfo px_fx_trace_contour = {
    .id = "trace_contour",
    .name = "Traçar contorno",
    .group = PX_FXG_STYLIZE,
    .run = trace_contour,
    .param_count = 2,
    .params = {{"level", "Nível", PX_PARAM_INT, 0, 255, 128, 1, "", NULL},
               {"edge", "Borda", PX_PARAM_CHOICE, 0, 1, 1, 1, "", "Inferior|Superior"}},
};

/*
 * Vento: de cada pixel que fica mais claro que o vizinho a favor do vento sai um
 * rastro clareando os pixels seguintes, com decaimento linear (Escalonado: sem
 * decaimento). O comprimento é sorteado por linha.
 */
enum { WD_METHOD, WD_DIRECTION };

static void wind(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    static const int longest[3] = {16, 48, 8};
    const int w = src->width, h = src->height, method = px_clampi((int)lroundf(e->v[WD_METHOD]), 0, 2);
    const int step = (int)lroundf(e->v[WD_DIRECTION]) == 0 ? -1 : 1; /* da direita: o rastro vai para a esquerda */
    const uint32_t seed = e->seed * 2246822519u + 4099u;
    fx_copy(src, dst);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int next = x + step;
            if (next < 0 || next >= w) continue;
            const uint8_t *s = px_raster_at(src, x, y);
            if (fx_luma(s) <= fx_luma(px_raster_at(src, next, y)) + 0.04f) continue;
            int length = 1 + (int)(px_hash3((uint32_t)y, (uint32_t)(x / 8), seed) % (uint32_t)longest[method]);
            for (int k = 1; k <= length; ++k) {
                int t = x + k * step;
                if (t < 0 || t >= w) break;
                float weight = method == 2 ? 1.0f : 1.0f - (float)k / (float)(length + 1);
                uint8_t *d = px_raster_at(dst, t, y);
                for (int c = 0; c < 3; ++c) {
                    float v = (float)s[c] * weight + (float)d[c] * (1.0f - weight);
                    if (v > (float)d[c]) d[c] = (uint8_t)lroundf(v);
                }
            }
        }
    }
}

const PxEffectInfo px_fx_wind = {
    .id = "wind",
    .name = "Vento",
    .group = PX_FXG_STYLIZE,
    .run = wind,
    .param_count = 2,
    .params = {{"method", "Método", PX_PARAM_CHOICE, 0, 2, 0, 1, "", "Vento|Rajada|Escalonado"},
               {"direction", "Direção", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Da direita|Da esquerda"}},
};
