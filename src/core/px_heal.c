#include "px_heal.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HEAL_PI 3.14159265358979f

/* ---------------------------------------------------------------------------
 * Grade da correção harmônica
 * ------------------------------------------------------------------------- */

enum { CELL_NONE, CELL_KNOWN, CELL_UNKNOWN };

typedef struct Grid {
    int w, h;
    uint8_t *state;
    float *v; /* 4 canais por célula */
} Grid;

static void grid_alloc(Grid *g, int w, int h) {
    g->w = w;
    g->h = h;
    g->state = px_calloc((size_t)w * (size_t)h, 1);
    g->v = px_calloc((size_t)w * (size_t)h * 4, sizeof(float));
}

static void grid_free(Grid *g) {
    free(g->state);
    free(g->v);
    memset(g, 0, sizeof *g);
}

static void add4(float sum[4], const float *v) {
    for (int c = 0; c < 4; ++c) sum[c] += v[c];
}

/* Sobre-relaxação sucessiva: cada incógnita tende à média dos vizinhos que existem. */
static void relax(Grid *g, int max_iter, float tolerance, float omega) {
    for (int it = 0; it < max_iter; ++it) {
        float worst = 0.0f;
        for (int y = 0; y < g->h; ++y) {
            for (int x = 0; x < g->w; ++x) {
                size_t i = (size_t)y * (size_t)g->w + (size_t)x;
                if (g->state[i] != CELL_UNKNOWN) continue;
                float sum[4] = {0, 0, 0, 0};
                int n = 0;
                if (x > 0 && g->state[i - 1]) add4(sum, &g->v[(i - 1) * 4]), ++n;
                if (x + 1 < g->w && g->state[i + 1]) add4(sum, &g->v[(i + 1) * 4]), ++n;
                if (y > 0 && g->state[i - (size_t)g->w]) add4(sum, &g->v[(i - (size_t)g->w) * 4]), ++n;
                if (y + 1 < g->h && g->state[i + (size_t)g->w]) add4(sum, &g->v[(i + (size_t)g->w) * 4]), ++n;
                if (!n) continue;
                float *v = &g->v[i * 4];
                for (int c = 0; c < 4; ++c) {
                    float next = v[c] + omega * (sum[c] / (float)n - v[c]);
                    worst = px_maxf(worst, fabsf(next - v[c]));
                    v[c] = next;
                }
            }
        }
        if (worst < tolerance) break;
    }
}

/* Do grosso para o fino: resolve numa grade com metade do lado e usa como ponto de partida. */
static void solve(Grid *g, int depth) {
    int side = px_maxi(g->w, g->h);
    if (depth < 12 && g->w >= 8 && g->h >= 8 && (size_t)g->w * (size_t)g->h > 1024) {
        Grid c;
        grid_alloc(&c, (g->w + 1) / 2, (g->h + 1) / 2);
        bool any_unknown = false;
        for (int cy = 0; cy < c.h; ++cy) {
            for (int cx = 0; cx < c.w; ++cx) {
                float sum[4] = {0, 0, 0, 0};
                int known = 0;
                bool unknown = false;
                for (int j = 0; j < 2; ++j) {
                    for (int i = 0; i < 2; ++i) {
                        int x = 2 * cx + i, y = 2 * cy + j;
                        if (x >= g->w || y >= g->h) continue;
                        size_t k = (size_t)y * (size_t)g->w + (size_t)x;
                        if (g->state[k] == CELL_KNOWN) add4(sum, &g->v[k * 4]), ++known;
                        else if (g->state[k] == CELL_UNKNOWN) unknown = true;
                    }
                }
                size_t ci = (size_t)cy * (size_t)c.w + (size_t)cx;
                if (known) {
                    c.state[ci] = CELL_KNOWN;
                    for (int ch = 0; ch < 4; ++ch) c.v[ci * 4 + (size_t)ch] = sum[ch] / (float)known;
                } else if (unknown) {
                    c.state[ci] = CELL_UNKNOWN;
                    any_unknown = true;
                }
            }
        }
        if (any_unknown) solve(&c, depth + 1);
        for (int y = 0; y < g->h; ++y)
            for (int x = 0; x < g->w; ++x) {
                size_t k = (size_t)y * (size_t)g->w + (size_t)x;
                if (g->state[k] == CELL_UNKNOWN)
                    memcpy(&g->v[k * 4], &c.v[((size_t)(y / 2) * (size_t)c.w + (size_t)(x / 2)) * 4], 4 * sizeof(float));
            }
        grid_free(&c);
        relax(g, depth == 0 ? 200 : 80, 2e-4f, 1.7f);
        return;
    }
    float omega = 2.0f / (1.0f + sinf(HEAL_PI / (float)px_maxi(side, 2)));
    relax(g, 4 * side + 64, 1e-5f, px_minf(omega, 1.95f));
}

/* ---------------------------------------------------------------------------
 * Recomposição
 * ------------------------------------------------------------------------- */

static float weight_at(PxWeightMap m, int x, int y) {
    if (x < m.rect.x || y < m.rect.y || x >= m.rect.x + m.rect.w || y >= m.rect.y + m.rect.h) return 0.0f;
    float w = m.data[(size_t)(y - m.rect.y) * (size_t)m.rect.w + (size_t)(x - m.rect.x)];
    return w > 0.0f ? px_minf(w, 1.0f) : 0.0f; /* NaN e negativos contam como 0 */
}

static bool inside(const PxRaster *r, int x, int y) { return x >= 0 && y >= 0 && x < r->width && y < r->height; }

bool px_heal_region(PxRaster *dst, const PxRaster *base, PxWeightMap weight, PxRect box, bool has_source, int dx,
                    int dy) {
    if (!dst || !base || !weight.data || dst->width != base->width || dst->height != base->height) return false;
    const PxRect full = px_rect(0, 0, base->width, base->height);
    box = px_rect_intersect(px_rect_intersect(box, full), weight.rect);
    if (px_rect_is_empty(box) || (size_t)box.w * (size_t)box.h > PX_HEAL_MAX_PIXELS) return false;
    if (has_source && (dx < -2 * PX_MAX_DIM || dx > 2 * PX_MAX_DIM || dy < -2 * PX_MAX_DIM || dy > 2 * PX_MAX_DIM))
        return false;

    const PxRect area = px_rect_intersect(px_rect(box.x - 1, box.y - 1, box.w + 2, box.h + 2), full);
    Grid g;
    grid_alloc(&g, area.w, area.h);
#define CELL(x, y) ((size_t)((y) - area.y) * (size_t)area.w + (size_t)((x) - area.x))

    /* incógnitas: pesos positivos cuja amostra existe */
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x)
            if (weight_at(weight, x, y) > 0.0f && (!has_source || inside(base, x + dx, y + dy)))
                g.state[CELL(x, y)] = CELL_UNKNOWN;

    /* borda: vizinhos das incógnitas guardam original − amostra (ou o original, sem origem) */
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            size_t i = CELL(x, y);
            if (g.state[i] == CELL_UNKNOWN) continue;
            bool next_to = (x > area.x && g.state[i - 1] == CELL_UNKNOWN) ||
                           (x + 1 < area.x + area.w && g.state[i + 1] == CELL_UNKNOWN) ||
                           (y > area.y && g.state[i - (size_t)area.w] == CELL_UNKNOWN) ||
                           (y + 1 < area.y + area.h && g.state[i + (size_t)area.w] == CELL_UNKNOWN);
            if (!next_to || (has_source && !inside(base, x + dx, y + dy))) continue;
            const uint8_t *b = px_raster_at(base, x, y);
            const uint8_t *s = has_source ? px_raster_at(base, x + dx, y + dy) : NULL;
            for (int c = 0; c < 4; ++c) g.v[i * 4 + (size_t)c] = px_unit(b[c]) - (s ? px_unit(s[c]) : 0.0f);
            g.state[i] = CELL_KNOWN;
        }
    }

    solve(&g, 0);

    bool changed = false;
    for (int y = box.y; y < box.y + box.h; ++y) {
        for (int x = box.x; x < box.x + box.w; ++x) {
            float w = weight_at(weight, x, y);
            if (w <= 0.0f) continue;
            const uint8_t *b = px_raster_at(base, x, y);
            uint8_t *o = px_raster_at(dst, x, y);
            uint8_t out[4];
            size_t i = CELL(x, y);
            if (g.state[i] == CELL_UNKNOWN) {
                const uint8_t *s = has_source ? px_raster_at(base, x + dx, y + dy) : NULL;
                for (int c = 0; c < 4; ++c) {
                    float f = px_clamp01((s ? px_unit(s[c]) : 0.0f) + g.v[i * 4 + (size_t)c]);
                    out[c] = px_byte(px_unit(b[c]) + (f - px_unit(b[c])) * w);
                }
            } else {
                memcpy(out, b, 4);
            }
            changed |= memcmp(out, b, 4) != 0;
            memcpy(o, out, 4);
        }
    }
#undef CELL
    grid_free(&g);
    return changed;
}

/* ---------------------------------------------------------------------------
 * Correspondência por proximidade
 * ------------------------------------------------------------------------- */

bool px_heal_find_source(const PxRaster *base, PxWeightMap weight, PxRect box, int *dx, int *dy) {
    if (!base || !weight.data || !dx || !dy) return false;
    const PxRect full = px_rect(0, 0, base->width, base->height);
    box = px_rect_intersect(px_rect_intersect(box, full), weight.rect);
    if (px_rect_is_empty(box)) return false;

    /* limites justos da área */
    int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x)
            if (weight_at(weight, x, y) > 0.0f) {
                x0 = px_mini(x0, x), y0 = px_mini(y0, y);
                x1 = px_maxi(x1, x), y1 = px_maxi(y1, y);
            }
    if (x0 > x1) return false;
    const PxRect spot = px_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    const int size = px_maxi(spot.w, spot.h), band = px_clampi(size / 4, 2, 16);
    const PxRect ring = px_rect_intersect(px_rect(spot.x - band, spot.y - band, spot.w + 2 * band, spot.h + 2 * band), full);

    /* distância (xadrez) até a área, para achar a faixa de borda */
    const int big = INT_MAX / 4;
    int *dist = px_malloc((size_t)ring.w * (size_t)ring.h * sizeof(int));
#define AT(x, y) dist[(size_t)(y) * (size_t)ring.w + (size_t)(x)]
    for (int y = 0; y < ring.h; ++y)
        for (int x = 0; x < ring.w; ++x) AT(x, y) = weight_at(weight, x + ring.x, y + ring.y) > 0.0f ? 0 : big;
    for (int y = 0; y < ring.h; ++y)
        for (int x = 0; x < ring.w; ++x) {
            int v = AT(x, y);
            if (x > 0) v = px_mini(v, AT(x - 1, y) + 1);
            if (y > 0) {
                v = px_mini(v, AT(x, y - 1) + 1);
                if (x > 0) v = px_mini(v, AT(x - 1, y - 1) + 1);
                if (x + 1 < ring.w) v = px_mini(v, AT(x + 1, y - 1) + 1);
            }
            AT(x, y) = v;
        }
    for (int y = ring.h - 1; y >= 0; --y)
        for (int x = ring.w - 1; x >= 0; --x) {
            int v = AT(x, y);
            if (x + 1 < ring.w) v = px_mini(v, AT(x + 1, y) + 1);
            if (y + 1 < ring.h) {
                v = px_mini(v, AT(x, y + 1) + 1);
                if (x + 1 < ring.w) v = px_mini(v, AT(x + 1, y + 1) + 1);
                if (x > 0) v = px_mini(v, AT(x - 1, y + 1) + 1);
            }
            AT(x, y) = v;
        }

    size_t count = 0;
    for (int y = 0; y < ring.h; ++y)
        for (int x = 0; x < ring.w; ++x) count += AT(x, y) > 0 && AT(x, y) <= band;
    if (!count) {
        free(dist);
        return false;
    }
    int *points = px_malloc(count * 2 * sizeof(int));
    size_t n = 0;
    for (int y = 0; y < ring.h; ++y)
        for (int x = 0; x < ring.w; ++x)
            if (AT(x, y) > 0 && AT(x, y) <= band) {
                points[n * 2] = x + ring.x;
                points[n * 2 + 1] = y + ring.y;
                ++n;
            }
#undef AT
    free(dist);
    const size_t stride = count > 4096 ? count / 4096 + 1 : 1;

    static const float scales[] = {1.0f, 1.5f, 2.25f, 3.0f};
    double best = INFINITY;
    bool found = false;
    for (size_t k = 0; k < sizeof scales / sizeof scales[0]; ++k) {
        float reach = scales[k] * (float)size + (float)band + 1.0f;
        for (int a = 0; a < 16; ++a) {
            float angle = (float)a * 2.0f * HEAL_PI / 16.0f;
            int ox = (int)lroundf(reach * cosf(angle)), oy = (int)lroundf(reach * sinf(angle));
            PxRect moved = px_rect(ring.x + ox, ring.y + oy, ring.w, ring.h);
            PxRect clipped = px_rect_intersect(moved, full);
            if (clipped.w != moved.w || clipped.h != moved.h) continue; /* a amostra precisa caber */
            if (!px_rect_is_empty(px_rect_intersect(moved, spot))) continue; /* nem cobrir a própria área */
            double score = 0.0;
            size_t used = 0;
            for (size_t i = 0; i < n; i += stride) {
                const uint8_t *p = px_raster_at(base, points[i * 2], points[i * 2 + 1]);
                const uint8_t *q = px_raster_at(base, points[i * 2] + ox, points[i * 2 + 1] + oy);
                for (int c = 0; c < 4; ++c) {
                    double diff = (double)p[c] - (double)q[c];
                    score += diff * diff;
                }
                ++used;
            }
            score /= (double)used;
            if (score < best) {
                best = score;
                *dx = ox;
                *dy = oy;
                found = true;
            }
        }
    }
    free(points);
    return found;
}

/* ---------------------------------------------------------------------------
 * Traço e correção
 * ------------------------------------------------------------------------- */

bool px_stroke_heal(PxStroke *s, PxDocument *d) {
    if (!s || !d || !s->active || s->target_mask || s->layer < 0 || s->layer >= d->layer_count) return false;
    PxLayer *l = &d->layers[s->layer];
    PxRaster *dst = l->pixels;
    if (!s->base || !s->coverage || dst->width != s->base->width || dst->height != s->base->height) return false;
    const PxRect full = px_rect(0, 0, dst->width, dst->height);
    PxRect box = px_rect_intersect(px_rect(s->touched.x - l->x, s->touched.y - l->y, s->touched.w, s->touched.h), full);
    if (px_rect_is_empty(box)) return false;

    /* peso = cobertura × seleção (a cobertura não é mais usada depois disto) */
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) {
            float *c = &s->coverage[(size_t)y * (size_t)dst->width + (size_t)x];
            if (*c > 0.0f) *c *= px_doc_selection_weight(d, x + l->x, y + l->y);
        }
    const PxWeightMap weight = {s->coverage, full};
    bool has_source = s->mode == PX_PAINT_CLONE;
    int dx = s->sample_dx, dy = s->sample_dy;
    if (!has_source) has_source = px_heal_find_source(s->base, weight, box, &dx, &dy);

    bool changed;
    if ((size_t)box.w * (size_t)box.h <= PX_HEAL_MAX_PIXELS) {
        changed = px_heal_region(dst, s->base, weight, box, has_source, dx, dy);
    } else {
        /* grande demais: desfaz as marcas do traço e não recupera */
        for (int y = box.y; y < box.y + box.h; ++y)
            memcpy(px_raster_at(dst, box.x, y), px_raster_at(s->base, box.x, y), (size_t)box.w * 4);
        changed = false;
    }
    s->changed = changed;
    PxRect area = px_rect(box.x + l->x, box.y + l->y, box.w, box.h);
    s->dirty = px_rect_union(s->dirty, area);
    s->touched = px_rect_union(s->touched, area);
    return changed;
}

bool px_patch_selection(PxDocument *d, int dx, int dy, PxRect *changed) {
    if (changed) *changed = px_rect(0, 0, 0, 0);
    if (!d || !d->selection || d->active < 0 || d->active >= d->layer_count) return false;
    if ((dx == 0 && dy == 0) || dx < -PX_MAX_DIM || dx > PX_MAX_DIM || dy < -PX_MAX_DIM || dy > PX_MAX_DIM)
        return false;
    PxRect sel;
    if (!px_doc_selection_bounds(d, &sel) || px_rect_is_empty(sel)) return false;
    if ((size_t)sel.w * (size_t)sel.h > PX_HEAL_MAX_PIXELS) return false;
    PxLayer *l = px_doc_active_layer(d);
    if (!px_layer_accepts_pixels(l)) return false;

    PxRaster *original = px_raster_retain(l->pixels);
    PxMask *original_mask = px_mask_retain(l->mask);
    const int original_x = l->x, original_y = l->y;
    px_doc_prepare_layer_edit(d, d->active);
    l = px_doc_active_layer(d);
    PxRaster *base = px_raster_clone(l->pixels);
    PxRect box = px_rect_intersect(px_rect(sel.x - l->x, sel.y - l->y, sel.w, sel.h),
                                   px_rect(0, 0, l->pixels->width, l->pixels->height));
    bool did = false;
    if (!px_rect_is_empty(box)) {
        float *w = px_malloc((size_t)box.w * (size_t)box.h * sizeof(float));
        for (int y = 0; y < box.h; ++y)
            for (int x = 0; x < box.w; ++x)
                w[(size_t)y * (size_t)box.w + (size_t)x] =
                    px_doc_selection_weight(d, box.x + x + l->x, box.y + y + l->y);
        did = px_heal_region(l->pixels, base, (PxWeightMap){w, box}, box, true, dx, dy);
        free(w);
    }
    px_raster_release(base);
    if (!did) {
        px_layer_set_content(l, original, original_mask, original_x, original_y);
        return false;
    }
    px_raster_release(original);
    px_mask_release(original_mask);
    if (changed) *changed = px_rect(box.x + l->x, box.y + l->y, box.w, box.h);
    return true;
}
