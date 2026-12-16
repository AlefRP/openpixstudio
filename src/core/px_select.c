#include "px_select.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Aumentar e Semelhante
 * ------------------------------------------------------------------------- */

typedef struct ColorRange {
    int lo[4], hi[4];
} ColorRange;

/*
 * Faixa das cores selecionadas, já alargada pela tolerância; false sem pixel selecionado.
 * Só a caixa dos bytes não nulos da seleção (cache do PxMask) pode ter pixels ≥ 128.
 */
static bool selected_range(const PxRaster *src, const PxMask *sel, int tolerance, ColorRange *range) {
    bool any = false;
    PxRect box;
    for (int c = 0; c < 4; ++c) {
        range->lo[c] = 255;
        range->hi[c] = 0;
    }
    if (!px_mask_bounds(sel, &box)) return false;
    for (int y = box.y; y < box.y + box.h; ++y) {
        const uint8_t *srow = sel->data + (size_t)y * (size_t)sel->width;
        for (int x = box.x; x < box.x + box.w; ++x) {
            if (srow[x] < 128) continue;
            const uint8_t *p = src->data + ((size_t)y * (size_t)sel->width + (size_t)x) * 4u;
            for (int c = 0; c < 4; ++c) {
                range->lo[c] = px_mini(range->lo[c], p[c]);
                range->hi[c] = px_maxi(range->hi[c], p[c]);
            }
            any = true;
        }
    }
    for (int c = 0; c < 4; ++c) {
        range->lo[c] -= tolerance;
        range->hi[c] += tolerance;
    }
    return any;
}

static inline bool in_range(const uint8_t *p, const ColorRange *range) {
    return p[0] >= range->lo[0] && p[0] <= range->hi[0] && p[1] >= range->lo[1] && p[1] <= range->hi[1] &&
           p[2] >= range->lo[2] && p[2] <= range->hi[2] && p[3] >= range->lo[3] && p[3] <= range->hi[3];
}

typedef struct SeedStack {
    int *xy;
    size_t count, cap;
} SeedStack;

static void push_seed(SeedStack *s, int x, int y) {
    if (s->count + 2 > s->cap) {
        s->cap = s->cap ? s->cap * 2 : 1024;
        s->xy = px_realloc(s->xy, s->cap * sizeof(int));
    }
    s->xy[s->count++] = x;
    s->xy[s->count++] = y;
}

/* Pixel ainda fora da seleção e com cor dentro da faixa: pode ser acrescentado. */
static inline bool candidate(const PxRaster *src, const PxMask *out, const ColorRange *range, int x, int y) {
    return out->data[(size_t)y * (size_t)out->width + (size_t)x] < 128 && in_range(px_raster_at(src, x, y), range);
}

PxMask *px_select_similar(const PxRaster *src, const PxMask *selection, int tolerance, bool contiguous) {
    if (!src || !selection || src->width != selection->width || src->height != selection->height) return NULL;
    ColorRange range;
    if (!selected_range(src, selection, px_clampi(tolerance, 0, 255), &range)) return NULL;
    const int w = src->width, h = src->height;
    PxMask *out = px_mask_clone(selection);

    if (!contiguous) {
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (candidate(src, out, &range, x, y)) out->data[(size_t)y * w + x] = 255;
        px_mask_invalidate(out); /* clone podia ter cache válido e foi reescrito direto */
        return out;
    }

    /* Sementes: candidatos encostados na seleção atual. Daí em diante é o mesmo
     * preenchimento por varredura da varinha: corridas horizontais inteiras e uma
     * semente por corrida nas linhas vizinhas. */
    PxRect sb;
    px_mask_bounds(selection, &sb); /* cache quente de selected_range */
    SeedStack stack = {0};
    for (int y = sb.y; y < sb.y + sb.h; ++y) {
        for (int x = sb.x; x < sb.x + sb.w; ++x) {
            if (selection->data[(size_t)y * w + x] < 128) continue;
            if (x > 0 && candidate(src, out, &range, x - 1, y)) push_seed(&stack, x - 1, y);
            if (x < w - 1 && candidate(src, out, &range, x + 1, y)) push_seed(&stack, x + 1, y);
            if (y > 0 && candidate(src, out, &range, x, y - 1)) push_seed(&stack, x, y - 1);
            if (y < h - 1 && candidate(src, out, &range, x, y + 1)) push_seed(&stack, x, y + 1);
        }
    }
    while (stack.count) {
        int y = stack.xy[--stack.count];
        int x = stack.xy[--stack.count];
        if (!candidate(src, out, &range, x, y)) continue; /* já preenchido por outra corrida */
        int xl = x, xr = x;
        while (xl > 0 && candidate(src, out, &range, xl - 1, y)) xl--;
        while (xr < w - 1 && candidate(src, out, &range, xr + 1, y)) xr++;
        memset(out->data + (size_t)y * w + xl, 255, (size_t)(xr - xl + 1));
        for (int ny = y - 1; ny <= y + 1; ny += 2) {
            if (ny < 0 || ny >= h) continue;
            bool in_run = false;
            for (int i = xl; i <= xr; ++i) {
                bool ok = candidate(src, out, &range, i, ny);
                if (ok && !in_run) push_seed(&stack, i, ny);
                in_run = ok;
            }
        }
    }
    free(stack.xy);
    px_mask_invalidate(out);
    return out;
}

/* ---------------------------------------------------------------------------
 * Intervalo de cores
 * ------------------------------------------------------------------------- */

#define TONE_SHADOWS_END 85.0f     /* terços da escala de luminosidade */
#define TONE_HIGHLIGHTS_START 170.0f

/* Quanto o tom fica fora da faixa pedida, em níveis; ≤ 0 dentro dela. */
static inline float tone_distance(PxColorRangeKind kind, float luma) {
    switch (kind) {
    case PX_RANGE_SHADOWS: return luma - TONE_SHADOWS_END;
    case PX_RANGE_HIGHLIGHTS: return TONE_HIGHLIGHTS_START - luma;
    default: return px_maxf(TONE_SHADOWS_END - luma, luma - TONE_HIGHLIGHTS_START);
    }
}

PxMask *px_select_color_range(const PxRaster *src, PxColorRangeKind kind, PxColor8 color, int fuzziness,
                              bool invert) {
    if (!src || (unsigned)kind >= PX_RANGE_COUNT) return NULL;
    const int w = src->width, h = src->height;
    const float span = (float)px_clampi(fuzziness, 0, PX_RANGE_FUZZINESS_MAX) + 1.0f;
    PxMask *out = px_mask_new(w, h);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        const uint8_t *p = px_raster_at(src, 0, y);
        uint8_t *o = out->data + (size_t)y * w;
        for (int x = 0; x < w; ++x, p += 4) {
            float distance;
            if (kind == PX_RANGE_SAMPLED) {
                int d = px_maxi(abs(p[0] - color.r), px_maxi(abs(p[1] - color.g), abs(p[2] - color.b)));
                distance = (float)d;
            } else {
                float luma = 0.299f * (float)p[0] + 0.587f * (float)p[1] + 0.114f * (float)p[2];
                distance = px_maxf(tone_distance(kind, luma), 0.0f);
            }
            float weight = px_clamp01(1.0f - distance / span) * px_unit(p[3]);
            o[x] = px_byte(invert ? 1.0f - weight : weight);
        }
    }
    return out;
}

/* ---------------------------------------------------------------------------
 * Seleção rápida
 * ------------------------------------------------------------------------- */

static float color_distance(const uint8_t *p, const float mean[4]) {
    float d = 0.0f;
    for (int c = 0; c < 4; ++c) d += ((float)p[c] - mean[c]) * ((float)p[c] - mean[c]);
    return sqrtf(d);
}

static float step_distance(const uint8_t *a, const uint8_t *b) {
    float d = 0.0f;
    for (int c = 0; c < 4; ++c) d += ((float)a[c] - (float)b[c]) * ((float)a[c] - (float)b[c]);
    return sqrtf(d);
}

PxMask *px_select_grow_seeds_in(const PxRaster *src, const PxMask *seeds, PxRect bounds, float reach,
                                PxRect *out_area) {
    if (!out_area) return NULL;
    *out_area = px_rect(0, 0, 0, 0);
    if (!src || !seeds || seeds->width != src->width || seeds->height != src->height) return NULL;
    bounds = px_rect_intersect(bounds, px_rect(0, 0, src->width, src->height));
    if (px_rect_is_empty(bounds)) return NULL;
    reach = px_clampf(isfinite(reach) ? reach : 64.0f, 1.0f, 4096.0f);
    const int grow = (int)ceilf(reach);
    PxRect area = px_rect_intersect(px_rect(bounds.x - grow, bounds.y - grow, bounds.w + 2 * grow, bounds.h + 2 * grow),
                                    px_rect(0, 0, src->width, src->height));

    /* média e espalhamento das cores das sementes (RGBA) */
    double sum[4] = {0, 0, 0, 0}, sq[4] = {0, 0, 0, 0};
    long count = 0;
    for (int y = bounds.y; y < bounds.y + bounds.h; ++y)
        for (int x = bounds.x; x < bounds.x + bounds.w; ++x) {
            if (px_mask_get(seeds, x, y) < 128) continue;
            const uint8_t *p = px_raster_at(src, x, y);
            for (int c = 0; c < 4; ++c) {
                sum[c] += p[c];
                sq[c] += (double)p[c] * p[c];
            }
            ++count;
        }
    if (count == 0) return NULL;
    float mean[4];
    double spread = 0.0;
    for (int c = 0; c < 4; ++c) {
        mean[c] = (float)(sum[c] / (double)count);
        spread += sq[c] / (double)count - (double)mean[c] * mean[c];
    }
    /* limiares em níveis de 8 bits: quanto mais variadas as sementes, mais longe a cor pode ir */
    const float limit = px_minf(32.0f + 2.0f * sqrtf((float)px_maxf(0.0f, (float)spread)), 140.0f);
    const float edge = px_maxf(24.0f, limit * 0.6f);

    const size_t n = (size_t)area.w * (size_t)area.h;
    int *dist = px_malloc(n * sizeof(int)); /* passos desde a semente mais próxima; -1 = fora */
    int *queue = px_malloc(n * sizeof(int));
    size_t head = 0, tail = 0;
    for (size_t i = 0; i < n; ++i) {
        int x = area.x + (int)(i % (size_t)area.w), y = area.y + (int)(i / (size_t)area.w);
        dist[i] = -1;
        if (px_mask_get(seeds, x, y) >= 128) {
            dist[i] = 0;
            queue[tail++] = (int)i;
        }
    }
    while (head < tail) {
        int i = queue[head++], x = i % area.w, y = i / area.w;
        if (dist[i] >= grow) continue;
        const uint8_t *p = px_raster_at(src, area.x + x, area.y + y);
        const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
        for (int k = 0; k < 4; ++k) {
            if (nx[k] < 0 || ny[k] < 0 || nx[k] >= area.w || ny[k] >= area.h) continue;
            int j = ny[k] * area.w + nx[k];
            if (dist[j] >= 0) continue;
            const uint8_t *q = px_raster_at(src, area.x + nx[k], area.y + ny[k]);
            if (color_distance(q, mean) > limit || step_distance(p, q) > edge) continue;
            dist[j] = dist[i] + 1;
            queue[tail++] = j;
        }
    }

    PxMask *out = px_mask_new(area.w, area.h);
    /* uma passada de maioria entre os 8 vizinhos alisa o serrilhado e fecha furos de um pixel */
    for (int y = 0; y < area.h; ++y)
        for (int x = 0; x < area.w; ++x) {
            size_t i = (size_t)y * (size_t)area.w + (size_t)x;
            int around = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if (!dx && !dy) continue;
                    int sx = x + dx, sy = y + dy;
                    if (sx >= 0 && sy >= 0 && sx < area.w && sy < area.h && dist[(size_t)sy * (size_t)area.w + (size_t)sx] >= 0)
                        ++around;
                }
            bool inside = dist[i] == 0 || (dist[i] > 0 ? around >= 3 : around >= 6);
            if (inside) out->data[i] = 255;
        }
    free(dist);
    free(queue);
    *out_area = area;
    return out;
}

PxMask *px_select_grow_seeds(const PxRaster *src, const PxMask *seeds, float reach) {
    PxRect bounds, area;
    if (!src || !seeds || seeds->width != src->width || seeds->height != src->height || !px_mask_bounds(seeds, &bounds))
        return NULL;
    PxMask *local = px_select_grow_seeds_in(src, seeds, bounds, reach, &area);
    if (!local) return NULL;
    PxMask *out = px_mask_new(src->width, src->height);
    for (int y = 0; y < area.h; ++y)
        memcpy(out->data + (size_t)(area.y + y) * (size_t)out->width + (size_t)area.x,
               local->data + (size_t)y * (size_t)area.w, (size_t)area.w);
    px_mask_release(local);
    return out;
}
