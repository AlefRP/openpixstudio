#include "px_fill.h"
#include "px_composite.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Região por semelhança de cor (varinha mágica e balde)
 * ------------------------------------------------------------------------- */

static inline bool similar(const uint8_t *p, const uint8_t *ref, int tol) {
    return abs(p[0] - ref[0]) <= tol && abs(p[1] - ref[1]) <= tol && abs(p[2] - ref[2]) <= tol &&
           abs(p[3] - ref[3]) <= tol;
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

PxMask *px_similar_region(const PxRaster *src, int sx, int sy, int tolerance, bool contiguous) {
    const int w = src->width, h = src->height;
    if (sx < 0 || sy < 0 || sx >= w || sy >= h) return NULL;
    tolerance = px_clampi(tolerance, 0, 255);
    uint8_t ref[4];
    memcpy(ref, px_raster_at(src, sx, sy), 4);
    PxMask *m = px_mask_new(w, h);

    if (!contiguous) {
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (similar(px_raster_at(src, x, y), ref, tolerance)) m->data[(size_t)y * w + x] = 255;
        return m;
    }

    /* Preenchimento por varredura: pinta corridas horizontais inteiras e
     * empilha uma semente por corrida nas linhas de cima e de baixo. */
    SeedStack stack = {0};
    push_seed(&stack, sx, sy);
    while (stack.count) {
        int y = stack.xy[--stack.count];
        int x = stack.xy[--stack.count];
        uint8_t *row = m->data + (size_t)y * w;
        if (row[x]) continue;
        int xl = x, xr = x;
        while (xl > 0 && !row[xl - 1] && similar(px_raster_at(src, xl - 1, y), ref, tolerance)) xl--;
        while (xr < w - 1 && !row[xr + 1] && similar(px_raster_at(src, xr + 1, y), ref, tolerance)) xr++;
        memset(row + xl, 255, (size_t)(xr - xl + 1));
        for (int ny = y - 1; ny <= y + 1; ny += 2) {
            if (ny < 0 || ny >= h) continue;
            const uint8_t *nrow = m->data + (size_t)ny * w;
            bool in_run = false;
            for (int i = xl; i <= xr; ++i) {
                bool ok = !nrow[i] && similar(px_raster_at(src, i, ny), ref, tolerance);
                if (ok && !in_run) push_seed(&stack, i, ny);
                in_run = ok;
            }
        }
    }
    free(stack.xy);
    return m;
}

/* ---------------------------------------------------------------------------
 * Escrita ponderada na camada ativa
 * ------------------------------------------------------------------------- */

/* "Normal" de uma cor com alfa e sobre o pixel p. */
static inline void paint_over(uint8_t *p, float r, float g, float b, float e) {
    float ba = px_unit(p[3]);
    float ao = e + ba * (1.0f - e);
    if (ao <= 0.0f) return;
    float kb = ba * (1.0f - e);
    p[0] = px_byte((r * e + px_unit(p[0]) * kb) / ao);
    p[1] = px_byte((g * e + px_unit(p[1]) * kb) / ao);
    p[2] = px_byte((b * e + px_unit(p[2]) * kb) / ao);
    p[3] = px_byte(ao);
}

/* Área de trabalho: limites da seleção (se houver) dentro do documento. */
static PxRect work_area(const PxDocument *d) {
    PxRect area = px_doc_rect(d);
    PxRect sel;
    if (px_doc_selection_bounds(d, &sel)) area = px_rect_intersect(area, sel);
    return area;
}

bool px_fill_mask(PxDocument *d, const PxMask *mask, PxColor8 color, float opacity, PxRect *dirty) {
    if (!px_doc_prepare_layer_edit(d, d->active)) return false;
    PxLayer *l = px_doc_active_layer(d);
    PxRect area = work_area(d);
    PxRect mb;
    if (mask) {
        if (!px_mask_bounds(mask, &mb)) return false;
        area = px_rect_intersect(area, mb);
    }
    const float r = px_unit(color.r), g = px_unit(color.g), b = px_unit(color.b);
    const float k = px_unit(color.a) * px_clamp01(opacity);
#pragma omp parallel for schedule(static)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            float e = k * px_doc_selection_weight(d, x, y);
            if (mask) e *= px_unit(px_mask_get(mask, x, y));
            if (e > 0.0f) paint_over(px_raster_at(l->pixels, x - l->x, y - l->y), r, g, b, e);
        }
    }
    if (dirty) *dirty = area;
    return true;
}

bool px_erase_mask(PxDocument *d, const PxMask *mask, float opacity, PxRect *dirty) {
    PxRect area = work_area(d), mb;
    if (!mask || mask->width != d->width || mask->height != d->height || !px_mask_bounds(mask, &mb)) return false;
    area = px_rect_intersect(area, mb);
    if (px_rect_is_empty(area) || !px_doc_prepare_layer_edit(d, d->active)) return false;
    PxLayer *l = px_doc_active_layer(d);
    const float k = px_clamp01(isfinite(opacity) ? opacity : 1.0f);
    int changed = 0;
#pragma omp parallel for schedule(static) reduction(| : changed)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            float e = k * px_doc_selection_weight(d, x, y) * px_unit(px_mask_get(mask, x, y));
            if (e <= 0.0f) continue;
            uint8_t *p = px_raster_at(l->pixels, x - l->x, y - l->y);
            uint8_t a = px_byte(px_unit(p[3]) * (1.0f - e));
            changed |= a != p[3];
            p[3] = a;
        }
    }
    if (dirty) *dirty = area;
    return changed != 0;
}

/* Semente fixa do modo Dissolver no preenchimento: o mesmo comando dá o mesmo padrão. */
#define FILL_DISSOLVE_SEED 0xf111u

bool px_fill_blend(PxDocument *d, const PxMask *mask, const PxFillOptions *o, PxRect *dirty) {
    if (!o) return false;
    PxRect area = o->ignore_selection ? px_doc_rect(d) : work_area(d);
    if (mask) {
        PxRect mb;
        if (!px_mask_bounds(mask, &mb)) return false;
        area = px_rect_intersect(area, mb);
    }
    if (px_rect_is_empty(area) || !px_doc_prepare_layer_edit(d, d->active)) return false;
    PxLayer *l = px_doc_active_layer(d);
    const float solid[3] = {px_unit(o->color.r), px_unit(o->color.g), px_unit(o->color.b)};
    const PxRaster *pattern = o->pattern && o->pattern->width > 0 && o->pattern->height > 0 ? o->pattern : NULL;
    const float k = (pattern ? 1.0f : px_unit(o->color.a)) * px_clamp01(o->opacity);
    const PxBlendMode chosen = (unsigned)o->mode < PX_BLEND_COUNT ? o->mode : PX_BLEND_NORMAL;
#pragma omp parallel for schedule(static)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            float e = k, color[3] = {solid[0], solid[1], solid[2]};
            if (pattern) { /* o padrão ladrilha a partir do canto da tela */
                const uint8_t *t = px_raster_at(pattern, x % pattern->width, y % pattern->height);
                for (int c = 0; c < 3; ++c) color[c] = px_unit(t[c]);
                e *= px_unit(t[3]);
            }
            if (!o->ignore_selection) e *= px_doc_selection_weight(d, x, y);
            if (mask) e *= px_unit(px_mask_get(mask, x, y));
            if (e <= 0.0f) continue;
            PxBlendMode mode = chosen;
            if (mode == PX_BLEND_DISSOLVE) { /* como na composição: o alfa vira sorteio por pixel */
                if (px_noise01(x, y, FILL_DISSOLVE_SEED) >= e) continue;
                e = 1.0f;
                mode = PX_BLEND_NORMAL;
            }
            uint8_t *p = px_raster_at(l->pixels, x - l->x, y - l->y);
            if (o->preserve_alpha) {
                if (p[3] == 0) continue;
                float base[3] = {px_unit(p[0]), px_unit(p[1]), px_unit(p[2])}, mixed[3];
                px_blend_rgb(mode, base, color, mixed);
                for (int c = 0; c < 3; ++c) p[c] = px_byte(base[c] + (mixed[c] - base[c]) * e);
            } else {
                float dst[4] = {px_unit(p[0]), px_unit(p[1]), px_unit(p[2]), px_unit(p[3])};
                const float src[4] = {color[0], color[1], color[2], e};
                px_blend_over(mode, dst, src);
                for (int c = 0; c < 4; ++c) p[c] = px_byte(dst[c]);
            }
        }
    }
    if (dirty) *dirty = area;
    return true;
}

bool px_erase_selection(PxDocument *d, PxRect *dirty) {
    if (!px_doc_prepare_layer_edit(d, d->active)) return false;
    PxLayer *l = px_doc_active_layer(d);
    PxRect area = work_area(d);
#pragma omp parallel for schedule(static)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            uint8_t *p = px_raster_at(l->pixels, x - l->x, y - l->y);
            p[3] = px_byte(px_unit(p[3]) * (1.0f - px_doc_selection_weight(d, x, y)));
        }
    }
    if (dirty) *dirty = area;
    return true;
}

/*
 * Posição no degradê (0 = cor inicial, 1 = cor final, sem limitar) do ponto
 * (px, py), relativo ao início, para o arrasto (vx, vy) de comprimento len.
 */
static inline float gradient_position(PxGradientKind kind, float px, float py, float vx, float vy, float len,
                                      float len2) {
    const float along = (px * vx + py * vy) / len2;  /* 1 no fim do arrasto */
    const float across = (px * vy - py * vx) / len2; /* 1 à mesma distância, na perpendicular */
    switch (kind) {
    case PX_GRADIENT_RADIAL: return sqrtf(px * px + py * py) / len;
    case PX_GRADIENT_ANGLE: {
        /* a tela tem y para baixo: `across` positivo é o sentido anti-horário visto pelo usuário */
        float turn = atan2f(across, along) * (float)(1.0 / 6.283185307179586);
        return turn < 0.0f ? turn + 1.0f : turn;
    }
    case PX_GRADIENT_REFLECTED: return fabsf(along);
    case PX_GRADIENT_DIAMOND: return fabsf(along) + fabsf(across);
    default: return along;
    }
}

static bool unit_color(const float c[4]) {
    for (int i = 0; i < 4; ++i)
        if (!isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f) return false;
    return true;
}

bool px_gradient_valid(const PxGradient *g) {
    if (!g || g->count < 2 || g->count > PX_GRADIENT_MAX_STOPS) return false;
    for (int i = 0; i < g->count; ++i) {
        float p = g->stops[i].position;
        if (!isfinite(p) || p < 0.0f || p > 1.0f || !unit_color(g->stops[i].color)) return false;
        if (i && p < g->stops[i - 1].position) return false;
    }
    return true;
}

void px_gradient_from_colors(PxGradient *g, const float c0[4], const float c1[4]) {
    memset(g, 0, sizeof *g);
    g->count = 2;
    g->stops[1].position = 1.0f;
    memcpy(g->stops[0].color, c0, sizeof g->stops[0].color);
    memcpy(g->stops[1].color, c1, sizeof g->stops[1].color);
}

void px_gradient_reverse(PxGradient *g) {
    for (int i = 0, j = g->count - 1; i < j; ++i, --j) {
        PxGradientStop t = g->stops[i];
        g->stops[i] = g->stops[j];
        g->stops[j] = t;
    }
    for (int i = 0; i < g->count; ++i) g->stops[i].position = 1.0f - g->stops[i].position;
}

void px_gradient_sample(const PxGradient *g, float t, float out[4]) {
    t = px_clamp01(isfinite(t) ? t : 0.0f);
    const PxGradientStop *s = g->stops;
    int i = 0;
    while (i + 1 < g->count && s[i + 1].position <= t) ++i;
    if (i + 1 >= g->count || t <= s[i].position) {
        memcpy(out, s[i].color, 4 * sizeof(float));
        return;
    }
    const float span = s[i + 1].position - s[i].position;
    const float u = span > 0.0f ? (t - s[i].position) / span : 0.0f;
    for (int c = 0; c < 4; ++c) out[c] = s[i].color[c] + (s[i + 1].color[c] - s[i].color[c]) * u;
}

bool px_draw_gradient_stops(PxDocument *d, float x0, float y0, float x1, float y1, PxGradientKind kind,
                            const PxGradient *g, float opacity, PxRect *dirty) {
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    if (len2 < 1e-6f || !px_gradient_valid(g)) return false;
    if (!px_doc_prepare_layer_edit(d, d->active)) return false;
    PxLayer *l = px_doc_active_layer(d);
    PxRect area = work_area(d);
    float len = sqrtf(len2);
    if ((unsigned)kind >= PX_GRADIENT_COUNT) kind = PX_GRADIENT_LINEAR;
    opacity = px_clamp01(opacity);
#pragma omp parallel for schedule(static)
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0;
            float c[4];
            px_gradient_sample(g, gradient_position(kind, px, py, vx, vy, len, len2), c);
            float e = c[3] * opacity * px_doc_selection_weight(d, x, y);
            if (e > 0.0f) paint_over(px_raster_at(l->pixels, x - l->x, y - l->y), c[0], c[1], c[2], e);
        }
    }
    if (dirty) *dirty = area;
    return true;
}

bool px_draw_gradient(PxDocument *d, float x0, float y0, float x1, float y1, PxGradientKind kind,
                      PxColor8 c0, PxColor8 c1, float opacity, PxRect *dirty) {
    const float a0[4] = {px_unit(c0.r), px_unit(c0.g), px_unit(c0.b), px_unit(c0.a)};
    const float a1[4] = {px_unit(c1.r), px_unit(c1.g), px_unit(c1.b), px_unit(c1.a)};
    PxGradient g;
    px_gradient_from_colors(&g, a0, a1);
    return px_draw_gradient_stops(d, x0, y0, x1, y1, kind, &g, opacity, dirty);
}

/* Multiplica o alfa de r (recorte de `area` do documento) pelo peso da seleção. */
static void apply_selection_alpha(const PxDocument *d, PxRaster *r, PxRect area) {
    if (!d->selection) return;
    for (int y = 0; y < r->height; ++y)
        for (int x = 0; x < r->width; ++x) {
            uint8_t *p = px_raster_at(r, x, y);
            p[3] = px_byte(px_unit(p[3]) * px_doc_selection_weight(d, x + area.x, y + area.y));
        }
}

PxRaster *px_copy_selection(const PxDocument *d, PxRect *out_area) {
    PxRect area = work_area(d);
    const PxLayer *l = &d->layers[d->active];
    PxRaster *r = px_raster_crop(l->pixels, px_rect(area.x - l->x, area.y - l->y, area.w, area.h));
    apply_selection_alpha(d, r, area);
    if (out_area) *out_area = area;
    return r;
}

PxRaster *px_copy_merged(const PxDocument *d, PxRect *out_area) {
    PxRect area = work_area(d);
    PxRaster *r = px_raster_new(area.w, area.h);
    px_composite_region(d, area, r->data, (size_t)r->width * 4u);
    apply_selection_alpha(d, r, area);
    if (out_area) *out_area = area;
    return r;
}

/* ---------------------------------------------------------------------------
 * Camadas de preenchimento
 * ------------------------------------------------------------------------- */

bool px_fill_spec_valid(const PxFillSpec *s) {
    return s && (unsigned)s->kind < PX_FILL_KIND_COUNT && (unsigned)s->gradient < PX_GRADIENT_COUNT &&
           unit_color(s->color) && unit_color(s->color2) && isfinite(s->angle) && s->angle >= -360.0f &&
           s->angle <= 360.0f && isfinite(s->scale) && s->scale >= PX_FILL_SCALE_MIN && s->scale <= PX_FILL_SCALE_MAX &&
           (s->stops.count == 0 || px_gradient_valid(&s->stops)) &&
           (s->kind != PX_FILL_PATTERN || (s->pattern && s->pattern->width > 0 && s->pattern->height > 0));
}

void px_fill_spec_copy(PxFillSpec *dst, const PxFillSpec *src) {
    *dst = *src;
    if (dst->pattern) px_raster_retain(dst->pattern);
}

void px_fill_spec_clear(PxFillSpec *s) {
    px_raster_release(s->pattern);
    s->pattern = NULL;
}

static void color_from8(float out[4], PxColor8 c) {
    out[0] = px_unit(c.r);
    out[1] = px_unit(c.g);
    out[2] = px_unit(c.b);
    out[3] = px_unit(c.a);
}

void px_fill_spec_default(PxFillSpec *s, PxFillKind kind, PxColor8 fg, PxColor8 bg) {
    memset(s, 0, sizeof *s);
    s->kind = (unsigned)kind < PX_FILL_KIND_COUNT ? kind : PX_FILL_SOLID;
    color_from8(s->color, fg);
    color_from8(s->color2, bg);
    s->gradient = PX_GRADIENT_LINEAR;
    s->angle = 90.0f;
    s->scale = 1.0f;
}

void px_fill_spec_render(const PxFillSpec *s, PxRaster *dst, int x, int y, int doc_w, int doc_h) {
    if (s->kind == PX_FILL_PATTERN && s->pattern) {
        /* ladrilhos de `scale` vezes o tamanho do padrão, a partir do canto da tela */
        const PxRaster *p = s->pattern;
        const float inv = 1.0f / px_clampf(s->scale, PX_FILL_SCALE_MIN, PX_FILL_SCALE_MAX);
#pragma omp parallel for schedule(static)
        for (int row = 0; row < dst->height; ++row) {
            int py = (int)floorf((float)(y + row) * inv) % p->height;
            if (py < 0) py += p->height;
            for (int col = 0; col < dst->width; ++col) {
                int px = (int)floorf((float)(x + col) * inv) % p->width;
                if (px < 0) px += p->width;
                memcpy(px_raster_at(dst, col, row), px_raster_at(p, px, py), 4);
            }
        }
        return;
    }
    PxGradient g;
    if (s->stops.count >= 2) g = s->stops;
    else px_gradient_from_colors(&g, s->color, s->color2);
    if (s->reverse) px_gradient_reverse(&g);
    if (s->kind == PX_FILL_SOLID) {
        const uint8_t px[4] = {px_byte(s->color[0]), px_byte(s->color[1]), px_byte(s->color[2]), px_byte(s->color[3])};
        size_t n = (size_t)dst->width * (size_t)dst->height;
        for (size_t i = 0; i < n; ++i) memcpy(dst->data + i * 4u, px, 4);
        return;
    }
    /* direção do degradê na tela (y para baixo) e meio comprimento: a projeção da tela nessa direção */
    const float radians = s->angle * (float)(3.14159265358979323846 / 180.0);
    const float dirx = cosf(radians), diry = -sinf(radians);
    const float half = 0.5f * s->scale * (fabsf(dirx) * (float)doc_w + fabsf(diry) * (float)doc_h);
    const float L = px_maxf(half, 0.5f);
    const float cx = 0.5f * (float)doc_w, cy = 0.5f * (float)doc_h;
    /* o linear vai de um lado ao outro do centro; as demais formas partem do centro */
    const bool linear = s->gradient == PX_GRADIENT_LINEAR;
    const float sx = linear ? cx - dirx * L : cx, sy = linear ? cy - diry * L : cy;
    const float vx = dirx * (linear ? 2.0f * L : L), vy = diry * (linear ? 2.0f * L : L);
    const float len2 = vx * vx + vy * vy, len = sqrtf(len2);
#pragma omp parallel for schedule(static)
    for (int row = 0; row < dst->height; ++row) {
        uint8_t *o = px_raster_at(dst, 0, row);
        for (int col = 0; col < dst->width; ++col, o += 4) {
            float px = (float)(x + col) + 0.5f - sx, py = (float)(y + row) + 0.5f - sy;
            float c[4];
            px_gradient_sample(&g, gradient_position(s->gradient, px, py, vx, vy, len, len2), c);
            for (int i = 0; i < 4; ++i) o[i] = px_byte(c[i]);
        }
    }
}
