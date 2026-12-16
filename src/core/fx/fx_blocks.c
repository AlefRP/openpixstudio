/*
 * fx_blocks.c — estilizações em blocos (especificacao/22): Extrusão e Ladrilhos.
 */
#include "fx_common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Preenchimento de polígono convexo (até 8 vértices), regra do centro do pixel.
 * ------------------------------------------------------------------------- */

typedef struct Point2 {
    float x, y;
} Point2;

typedef void (*SpanFn)(void *ctx, int y, int x0, int x1);

static void fill_convex(const Point2 *p, int n, int w, int h, SpanFn span, void *ctx) {
    float top = p[0].y, bottom = p[0].y;
    for (int i = 1; i < n; ++i) {
        top = px_minf(top, p[i].y);
        bottom = px_maxf(bottom, p[i].y);
    }
    int y0 = px_maxi(0, (int)ceilf(top - 0.5f)), y1 = px_mini(h - 1, (int)floorf(bottom - 0.5f));
    for (int y = y0; y <= y1; ++y) {
        float cy = (float)y + 0.5f, left = 1e30f, right = -1e30f;
        for (int i = 0; i < n; ++i) {
            Point2 a = p[i], b = p[(i + 1) % n];
            if ((a.y <= cy && b.y > cy) || (b.y <= cy && a.y > cy)) {
                float x = a.x + (cy - a.y) * (b.x - a.x) / (b.y - a.y);
                left = px_minf(left, x);
                right = px_maxf(right, x);
            }
        }
        if (left > right) continue;
        int x0 = px_maxi(0, (int)ceilf(left - 0.5f)), x1 = px_mini(w - 1, (int)floorf(right - 0.5f));
        if (x0 <= x1) span(ctx, y, x0, x1);
    }
}

/* ---------------------------------------------------------------------------
 * Extrusão: cada célula da grade sobe como bloco (ou pirâmide) visto de cima do
 * centro da imagem; os mais baixos e os mais longe do centro vão primeiro.
 * ------------------------------------------------------------------------- */

enum { EX_TYPE, EX_SIZE, EX_DEPTH, EX_DEPTH_MODE, EX_SOLID };

typedef struct Block {
    PxRect cell;
    float height, distance;
    uint8_t color[4];
} Block;

typedef struct FlatSpan {
    PxRaster *dst;
    uint8_t color[4];
} FlatSpan;

static void flat_span(void *ctx, int y, int x0, int x1) {
    FlatSpan *f = ctx;
    for (int x = x0; x <= x1; ++x) memcpy(px_raster_at(f->dst, x, y), f->color, 4);
}

/* Frente com a imagem da célula: o quadrado projetado volta linearmente à célula. */
typedef struct ImageSpan {
    PxRaster *dst;
    const PxRaster *src;
    PxRect cell;
    Point2 origin;
    float scale;
} ImageSpan;

static void image_span(void *ctx, int y, int x0, int x1) {
    ImageSpan *f = ctx;
    for (int x = x0; x <= x1; ++x) {
        int sx = f->cell.x + (int)(((float)x + 0.5f - f->origin.x) / f->scale);
        int sy = f->cell.y + (int)(((float)y + 0.5f - f->origin.y) / f->scale);
        sx = px_clampi(sx, f->cell.x, f->cell.x + f->cell.w - 1);
        sy = px_clampi(sy, f->cell.y, f->cell.y + f->cell.h - 1);
        memcpy(px_raster_at(f->dst, x, y), px_raster_at(f->src, sx, sy), 4);
    }
}

static int block_order(const void *a, const void *b) {
    const Block *p = a, *q = b;
    if (p->height != q->height) return p->height < q->height ? -1 : 1;
    if (p->distance != q->distance) return p->distance > q->distance ? -1 : 1;
    return 0;
}

static void shade(uint8_t out[4], const uint8_t color[4], float k) {
    for (int c = 0; c < 3; ++c) out[c] = (uint8_t)px_clampi((int)lroundf((float)color[c] * k), 0, 255);
    out[3] = color[3];
}

static void extrude(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    const bool pyramids = (int)lroundf(e->v[EX_TYPE]) == 1, by_level = (int)lroundf(e->v[EX_DEPTH_MODE]) == 1;
    const bool solid = e->v[EX_SOLID] >= 0.5f;
    const int size = px_clampi((int)lroundf(e->v[EX_SIZE]), 2, 255);
    const float depth = px_clampf(e->v[EX_DEPTH], 1.0f, 255.0f);
    const float cx = (float)w * 0.5f, cy = (float)h * 0.5f;
    /* olho acima do centro: perto o bastante para a altura aparecer, sempre acima do bloco mais alto */
    const float eye = px_maxf(depth + 32.0f, (float)px_maxi(w, h) * 0.6f);
    const int cols = (w + size - 1) / size, rows = (h + size - 1) / size;
    Block *blocks = px_malloc((size_t)cols * (size_t)rows * sizeof(Block));
    int count = 0;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            Block *b = &blocks[count++];
            b->cell = px_rect_intersect(px_rect(i * size, j * size, size, size), px_rect(0, 0, w, h));
            double acc[4] = {0, 0, 0, 0};
            for (int y = b->cell.y; y < b->cell.y + b->cell.h; ++y)
                for (int x = b->cell.x; x < b->cell.x + b->cell.w; ++x) {
                    const uint8_t *p = px_raster_at(src, x, y);
                    for (int c = 0; c < 3; ++c) acc[c] += (double)p[c] * p[3];
                    acc[3] += p[3];
                }
            double n = (double)b->cell.w * b->cell.h;
            for (int c = 0; c < 3; ++c) b->color[c] = acc[3] > 0.0 ? (uint8_t)(acc[c] / acc[3] + 0.5) : 0;
            b->color[3] = (uint8_t)(acc[3] / n + 0.5);
            float level = (float)(0.299 * b->color[0] + 0.587 * b->color[1] + 0.114 * b->color[2]) / 255.0f;
            float pick = by_level ? level : px_noise01(i, j, e->seed * 2654435761u + 3u);
            b->height = depth * pick;
            float mx = (float)b->cell.x + (float)b->cell.w * 0.5f - cx, my = (float)b->cell.y + (float)b->cell.h * 0.5f - cy;
            b->distance = mx * mx + my * my;
        }
    qsort(blocks, (size_t)count, sizeof(Block), block_order);
    memset(dst->data, 0, px_raster_bytes(dst));
    for (int k = 0; k < count; ++k) {
        const Block *b = &blocks[k];
        const float scale = eye / px_maxf(1.0f, eye - b->height); /* projeção a partir do centro */
        Point2 base[4] = {{(float)b->cell.x, (float)b->cell.y},
                          {(float)(b->cell.x + b->cell.w), (float)b->cell.y},
                          {(float)(b->cell.x + b->cell.w), (float)(b->cell.y + b->cell.h)},
                          {(float)b->cell.x, (float)(b->cell.y + b->cell.h)}};
        Point2 top[4];
        for (int v = 0; v < 4; ++v) top[v] = (Point2){cx + (base[v].x - cx) * scale, cy + (base[v].y - cy) * scale};
        static const float side_shade[4] = {0.85f, 0.6f, 0.45f, 0.7f}; /* cima, direita, baixo, esquerda */
        FlatSpan flat = {dst, {0, 0, 0, 0}};
        if (pyramids) {
            Point2 apex = {cx + ((float)b->cell.x + (float)b->cell.w * 0.5f - cx) * scale,
                           cy + ((float)b->cell.y + (float)b->cell.h * 0.5f - cy) * scale};
            for (int f = 0; f < 4; ++f) {
                Point2 tri[3] = {base[f], base[(f + 1) % 4], apex};
                shade(flat.color, b->color, side_shade[f] + 0.15f);
                fill_convex(tri, 3, w, h, flat_span, &flat);
            }
            continue;
        }
        for (int f = 0; f < 4; ++f) {
            Point2 quad[4] = {base[f], base[(f + 1) % 4], top[(f + 1) % 4], top[f]};
            shade(flat.color, b->color, side_shade[f]);
            fill_convex(quad, 4, w, h, flat_span, &flat);
        }
        if (solid) {
            memcpy(flat.color, b->color, 4);
            fill_convex(top, 4, w, h, flat_span, &flat);
        } else {
            ImageSpan img = {dst, src, b->cell, top[0], scale};
            fill_convex(top, 4, w, h, image_span, &img);
        }
    }
    free(blocks);
}

const PxEffectInfo px_fx_extrude = {
    .id = "extrude",
    .name = "Extrusão",
    .group = PX_FXG_STYLIZE,
    .run = extrude,
    .param_count = 5,
    .params = {{"type", "Tipo", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Blocos|Pirâmides"},
               {"size", "Tamanho", PX_PARAM_INT, 2, 255, 30, 1, "px", NULL},
               {"depth", "Profundidade", PX_PARAM_INT, 1, 255, 30, 1, "", NULL},
               {"depth_mode", "Altura", PX_PARAM_CHOICE, 0, 1, 1, 1, "", "Aleatória|Por nível"},
               {"solid", "Frentes sólidas", PX_PARAM_BOOL, 0, 1, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Ladrilhos: a imagem é cortada em quadrados, cada um deslocado por sorteio
 * sobre o fundo escolhido.
 * ------------------------------------------------------------------------- */

enum { TL_COUNT, TL_OFFSET, TL_FILL };

static void tiles(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height, fill = px_clampi((int)lroundf(e->v[TL_FILL]), 0, 4);
    const int count = px_clampi((int)lroundf(e->v[TL_COUNT]), 1, 99);
    const int size = px_maxi(1, px_mini(w, h) / count);
    const int reach = (int)lroundf((float)size * px_clampf(e->v[TL_OFFSET], 1.0f, 99.0f) / 100.0f);
    const uint32_t seed = e->seed * 2654435761u + 1213u;
    size_t n = (size_t)w * (size_t)h;
    if (fill <= 1) {
        const PxColor8 c = fill == 0 ? e->bg : e->fg;
        for (size_t i = 0; i < n; ++i) {
            uint8_t *d = dst->data + i * 4;
            d[0] = c.r;
            d[1] = c.g;
            d[2] = c.b;
            d[3] = 255;
        }
    } else if (fill == 2) {
        for (size_t i = 0; i < n; ++i) {
            const uint8_t *s = src->data + i * 4;
            uint8_t *d = dst->data + i * 4;
            for (int c = 0; c < 3; ++c) d[c] = (uint8_t)(255 - s[c]);
            d[3] = s[3];
        }
    } else if (fill == 3) {
        fx_copy(src, dst);
    } else {
        memset(dst->data, 0, n * 4u);
    }
    const int cols = (w + size - 1) / size, rows = (h + size - 1) / size;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            int dx = 0, dy = 0;
            if (reach > 0) {
                dx = (int)(px_hash3((uint32_t)i, (uint32_t)j, seed) % (uint32_t)(2 * reach + 1)) - reach;
                dy = (int)(px_hash3((uint32_t)i, (uint32_t)j, seed ^ 0x9e3779b9u) % (uint32_t)(2 * reach + 1)) - reach;
            }
            PxRect cell = px_rect_intersect(px_rect(i * size, j * size, size, size), px_rect(0, 0, w, h));
            PxRect to = px_rect_intersect(px_rect(cell.x + dx, cell.y + dy, cell.w, cell.h), px_rect(0, 0, w, h));
            if (to.w <= 0 || to.h <= 0) continue;
            for (int y = to.y; y < to.y + to.h; ++y)
                memcpy(px_raster_at(dst, to.x, y), px_raster_at(src, to.x - dx, y - dy), (size_t)to.w * 4u);
        }
}

const PxEffectInfo px_fx_tiles = {
    .id = "tiles",
    .name = "Ladrilhos",
    .group = PX_FXG_STYLIZE,
    .run = tiles,
    .uses_colors = true,
    .param_count = 3,
    .params = {{"count", "Ladrilhos", PX_PARAM_INT, 1, 99, 10, 1, "", NULL},
               {"offset", "Deslocamento máximo", PX_PARAM_INT, 1, 99, 10, 1, "%", NULL},
               {"fill", "Preencher com", PX_PARAM_CHOICE, 0, 4, 0, 1, "",
                "Cor de fundo|Cor de frente|Imagem invertida|Imagem|Transparente"}},
};
