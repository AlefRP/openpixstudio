#include "px_paint.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PAINT_PI 3.14159265358979f

/* Intensidade de um carimbo de desfoque/nitidez em relação à intensidade escolhida (especificacao/18). */
#define BLUR_PER_DAB 0.5f
#define SHARPEN_PER_DAB 0.25f
#define SHARPEN_GAIN 2.0f
#define MARK_TINT 0.6f

void px_brush_init(PxBrush *b, float size, float hardness) {
    memset(b, 0, sizeof *b);
    b->size = size;
    b->hardness = hardness;
    b->opacity = 1.0f;
    b->flow = 1.0f;
    b->spacing = 0.25f;
    b->roundness = 1.0f;
    b->min_size = 0.25f;
}

static float finite_or(float value, float fallback) { return isfinite(value) ? value : fallback; }

PxBrush px_brush_clamped(const PxBrush *b) {
    PxBrush o = *b;
    o.size = px_clampf(finite_or(b->size, 20.0f), 1.0f, 1000.0f);
    o.hardness = px_clamp01(finite_or(b->hardness, 1.0f));
    o.opacity = px_clampf(finite_or(b->opacity, 1.0f), 0.01f, 1.0f);
    o.flow = px_clampf(finite_or(b->flow, 1.0f), 0.01f, 1.0f);
    o.spacing = px_clampf(finite_or(b->spacing, 0.25f), 0.01f, 2.0f);
    float angle = fmodf(finite_or(b->angle, 0.0f), 360.0f);
    if (angle > 180.0f) angle -= 360.0f;
    if (angle < -180.0f) angle += 360.0f;
    o.angle = angle;
    o.roundness = px_clampf(finite_or(b->roundness, 1.0f), 0.01f, 1.0f);
    o.min_size = px_clamp01(finite_or(b->min_size, 0.25f));
    o.smoothing = px_clamp01(finite_or(b->smoothing, 0.0f));
    o.tip = px_maxi(0, b->tip);
    return o;
}

/* Ângulo positivo gira a ponta no sentido anti-horário na tela (y da imagem cresce para baixo). */
static void setup_tip(PxStroke *s) {
    float radians = s->brush.angle * PAINT_PI / 180.0f;
    s->tip_cos = cosf(radians);
    s->tip_sin = sinf(radians);
    s->tip_inv_round = 1.0f / s->brush.roundness;
    s->flip_x = s->flip_y = 1.0f;
}

static bool uses_patch(PxPaintMode mode) { return mode == PX_PAINT_SMUDGE; }

bool px_stroke_begin_ex(PxStroke *s, PxDocument *d, const PxBrush *b, PxPaintMode mode, PxColor8 color,
                        const PxPaintOptions *options) {
    memset(s, 0, sizeof *s);
    if (!d || !b || d->active < 0 || d->active >= d->layer_count || (unsigned)mode >= PX_PAINT_MODE_COUNT) return false;
    PxLayer *l = px_doc_active_layer(d);
    if (!px_layer_accepts_pixels(l)) return false;

    PxRect lr = px_layer_rect(l);
    if (px_rect_intersect(lr, px_doc_rect(d)).w == d->width &&
        px_rect_intersect(lr, px_doc_rect(d)).h == d->height) {
        /* A camada já cobre o documento: os pixels atuais viram a base (sem copiar)
         * e a camada ganha uma cópia exclusiva para receber a tinta. */
        s->base = px_raster_retain(l->pixels);
        px_raster_make_unique(&l->pixels);
    } else {
        px_doc_prepare_layer_edit(d, d->active);
        s->base = px_raster_clone(l->pixels);
    }

    s->active = true;
    s->brush = px_brush_clamped(b);
    s->mode = mode;
    s->options = options ? *options : (PxPaintOptions){PX_TONE_MIDTONES, false, false, 0, false, false, false};
    if ((unsigned)s->options.range >= PX_TONE_COUNT) s->options.range = PX_TONE_MIDTONES;
    s->options.tolerance = px_clampi(s->options.tolerance, 0, 255);
    s->color = color;
    s->layer = d->active;
    s->coverage = px_calloc((size_t)l->pixels->width * (size_t)l->pixels->height, sizeof(float));
    if (uses_patch(mode)) {
        s->patch_side = (int)ceilf(s->brush.size) + 3;
        s->patch = px_calloc((size_t)s->patch_side * (size_t)s->patch_side * 4, sizeof(float));
    }
    setup_tip(s);
    s->dirty = s->touched = px_rect(0, 0, 0, 0);
    return true;
}

bool px_stroke_begin(PxStroke *s, PxDocument *d, const PxBrush *b, PxPaintMode mode, PxColor8 color) {
    return px_stroke_begin_ex(s, d, b, mode, color, NULL);
}

bool px_stroke_begin_mask(PxStroke *s, PxMask *mask, int origin_x, int origin_y, bool selection_weighted,
                          const PxBrush *b, bool hard, uint8_t value) {
    memset(s, 0, sizeof *s);
    if (!mask || !b || mask->refcount != 1) return false;
    s->active = true;
    s->brush = px_brush_clamped(b);
    s->mode = hard ? PX_PAINT_PENCIL : PX_PAINT_BRUSH;
    s->target_mask = mask;
    s->base_mask = px_mask_clone(mask);
    s->origin_x = origin_x;
    s->origin_y = origin_y;
    s->selection_weighted = selection_weighted;
    s->value = value;
    s->coverage = px_calloc((size_t)mask->width * (size_t)mask->height, sizeof(float));
    setup_tip(s);
    s->dirty = s->touched = px_rect(0, 0, 0, 0);
    return true;
}

void px_stroke_set_lag(PxStroke *s, float radius) {
    s->lag_radius = isfinite(radius) ? px_clampf(radius, 0.0f, 4096.0f) : 0.0f;
}

void px_stroke_set_source(PxStroke *s, PxRaster *source, int x, int y) {
    PxRaster *old = s->source;
    s->source = source ? px_raster_retain(source) : NULL;
    s->source_x = x;
    s->source_y = y;
    px_raster_release(old);
}

void px_stroke_set_symmetry(PxStroke *s, int axes, float cx, float cy) {
    if (!isfinite(cx) || !isfinite(cy)) axes = 0;
    s->symmetry = axes & (PX_SYMMETRY_VERTICAL | PX_SYMMETRY_HORIZONTAL);
    s->sym_cx = cx;
    s->sym_cy = cy;
}

void px_stroke_set_tip(PxStroke *s, PxMask *tip) {
    PxMask *old = s->tip;
    s->tip = tip && tip->width > 0 && tip->height > 0 ? px_mask_retain(tip) : NULL;
    px_mask_release(old);
}

PxMask *px_tip_from_raster(const PxRaster *src, PxRect area, const PxMask *selection, int max_side) {
    if (!src || max_side < 1) return NULL;
    area = px_rect_intersect(area, px_rect(0, 0, src->width, src->height));
    if (px_rect_is_empty(area)) return NULL;
    PxMask *ink = px_mask_new(area.w, area.h);
    for (int y = 0; y < area.h; ++y)
        for (int x = 0; x < area.w; ++x) {
            const uint8_t *p = px_raster_at(src, area.x + x, area.y + y);
            float l = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
            float v = (1.0f - l) * px_unit(p[3]);
            if (selection) v *= px_unit(px_mask_get(selection, area.x + x, area.y + y));
            ink->data[(size_t)y * (size_t)area.w + (size_t)x] = px_byte(v);
        }
    PxRect used;
    if (!px_mask_bounds(ink, &used)) {
        px_mask_release(ink);
        return NULL;
    }
    PxMask *tip = px_mask_crop(ink, used);
    px_mask_release(ink);
    int side = px_maxi(tip->width, tip->height);
    if (side > max_side) {
        float k = (float)max_side / (float)side;
        PxMask *small = px_mask_resampled(tip, px_maxi(1, (int)lroundf((float)tip->width * k)),
                                          px_maxi(1, (int)lroundf((float)tip->height * k)));
        px_mask_release(tip);
        tip = small;
    }
    return tip;
}

/* ---------------------------------------------------------------------------
 * Ponta
 * ------------------------------------------------------------------------- */

/* Raio do carimbo: com pressão no tamanho, vai de min_size (pressão 0) ao tamanho cheio. */
static float dab_radius(const PxStroke *s, float pressure) {
    float scale = s->brush.pressure_size ? s->brush.min_size + (1.0f - s->brush.min_size) * pressure : 1.0f;
    return px_maxf(0.5f, s->brush.size * 0.5f * scale);
}

/* Teto da cobertura do carimbo: a opacidade, escalada pela pressão quando pedido. */
static float dab_cap(const PxStroke *s, float pressure) {
    return s->brush.opacity * (s->brush.pressure_opacity ? pressure : 1.0f);
}

/* Ponta amostrada: a forma ocupa o diâmetro no lado maior; amostragem bilinear. */
static float sampled_tip(const PxMask *tip, float u, float v, float r) {
    float scale = (float)px_maxi(tip->width, tip->height) / (2.0f * r);
    float fx = u * scale + (float)tip->width * 0.5f - 0.5f, fy = v * scale + (float)tip->height * 0.5f - 0.5f;
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float tx = fx - (float)x0, ty = fy - (float)y0, sum = 0.0f;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            int x = x0 + i, y = y0 + j;
            if (x < 0 || y < 0 || x >= tip->width || y >= tip->height) continue;
            sum += (i ? tx : 1.0f - tx) * (j ? ty : 1.0f - ty) * px_unit(px_mask_get(tip, x, y));
        }
    return sum;
}

/* Intensidade da ponta no deslocamento (dx, dy) do centro (perfil da ficha 05, em elipse). */
static float tip_at(const PxStroke *s, float dx, float dy, float r) {
    dx *= s->flip_x; /* carimbo espelhado: a ponta também espelha */
    dy *= s->flip_y;
    float u = dx * s->tip_cos - dy * s->tip_sin;                        /* eixo maior */
    float v = (dx * s->tip_sin + dy * s->tip_cos) * s->tip_inv_round; /* eixo menor, esticado */
    if (s->tip) {
        float t = sampled_tip(s->tip, u, v, r);
        return s->mode == PX_PAINT_PENCIL ? (t >= 0.5f ? 1.0f : 0.0f) : t;
    }
    float dist = sqrtf(u * u + v * v);
    if (s->mode == PX_PAINT_PENCIL) return dist <= px_maxf(r, 0.5f) ? 1.0f : 0.0f;
    if (dist >= r) return 0.0f;
    float core = r * s->brush.hardness;
    if (r - core < 1.0f) core = px_maxf(0.0f, r - 1.0f); /* pelo menos 1 px de transição */
    if (dist <= core) return 1.0f;
    float t = (dist - core) / (r - core);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

/* Caixa do carimbo em coordenadas locais (lx, ly), limitada a w×h. */
static PxRect dab_box(float lx, float ly, float r, int w, int h) {
    float reach = r + 1.0f;
    PxRect box = px_rect((int)floorf(lx - reach), (int)floorf(ly - reach), 0, 0);
    box.w = (int)ceilf(lx + reach) - box.x + 1;
    box.h = (int)ceilf(ly + reach) - box.y + 1;
    return px_rect_intersect(box, px_rect(0, 0, w, h));
}

static void mark_dirty(PxStroke *s, PxRect area) {
    s->dirty = px_rect_union(s->dirty, area);
    s->touched = px_rect_union(s->touched, area);
}

/* ---------------------------------------------------------------------------
 * Fórmulas do retoque (especificacao/18)
 * ------------------------------------------------------------------------- */

static float luma(const float rgb[3]) { return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2]; }

float px_tone_weight(PxToneRange range, float l) {
    l = px_clamp01(finite_or(l, 0.0f));
    switch (range) {
    case PX_TONE_SHADOWS: return (1.0f - l) * (1.0f - l);
    case PX_TONE_HIGHLIGHTS: return l * l;
    default: return 4.0f * l * (1.0f - l);
    }
}

void px_dodge_burn_rgb(float rgb[3], float amount, PxToneRange range, bool burn) {
    float a = px_clamp01(finite_or(amount, 0.0f)) * px_tone_weight(range, luma(rgb));
    for (int i = 0; i < 3; ++i)
        rgb[i] = burn ? rgb[i] * (1.0f - a) : 1.0f - (1.0f - rgb[i]) * (1.0f - a);
}

void px_sponge_rgb(float rgb[3], float amount, bool saturate) {
    float a = px_clamp01(finite_or(amount, 0.0f)), y = luma(rgb);
    for (int i = 0; i < 3; ++i)
        rgb[i] = saturate ? px_clamp01(y + (rgb[i] - y) * (1.0f + a)) : rgb[i] + (y - rgb[i]) * a;
}

/* ---------------------------------------------------------------------------
 * Carimbos
 * ------------------------------------------------------------------------- */

/* Carimbo na máscara: aproxima o tom do pixel de s->value na proporção da cobertura. */
static void stamp_mask(PxStroke *s, const PxDocument *d, float cx, float cy, float r, float cap) {
    PxMask *m = s->target_mask;
    float lx = cx - (float)s->origin_x, ly = cy - (float)s->origin_y;
    PxRect box = dab_box(lx, ly, r, m->width, m->height);
    if (px_rect_is_empty(box)) return;
    const float flow = s->brush.flow, target = px_unit(s->value);
    bool mask_changed = false;
    for (int y = box.y; y < box.y + box.h; ++y) {
        float dy = (float)y + 0.5f - ly;
        for (int x = box.x; x < box.x + box.w; ++x) {
            float tip = tip_at(s, (float)x + 0.5f - lx, dy, r);
            if (tip <= 0.0f) continue;
            size_t i = (size_t)y * (size_t)m->width + (size_t)x;
            float *c = &s->coverage[i];
            if (*c >= cap) continue;
            *c += (cap - *c) * tip * flow;
            float e = *c;
            if (s->selection_weighted) e *= px_doc_selection_weight(d, x + s->origin_x, y + s->origin_y);
            float base = px_unit(s->base_mask->data[i]);
            uint8_t next = px_byte(base + (target - base) * e);
            if (next != m->data[i]) {
                s->changed = true;
                mask_changed = true;
                m->data[i] = next;
            }
        }
    }
    /* A máscara alvo pode ser a seleção (com cache) ou a máscara da camada. */
    if (mask_changed) px_mask_invalidate(m);
    mark_dirty(s, px_rect(box.x + s->origin_x, box.y + s->origin_y, box.w, box.h));
}

/* Escreve RGBA e registra se mudou. */
static void put(PxStroke *s, uint8_t *o, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    s->changed |= o[0] != r || o[1] != g || o[2] != b || o[3] != a;
    o[0] = r;
    o[1] = g;
    o[2] = b;
    o[3] = a;
}

static void premul(const uint8_t *p, float out[4]);
static void put_premul(PxStroke *s, uint8_t *o, const float v[4]);

/* Pincel, lápis, borracha, clone, histórico e o retoque tonal: recalculados a partir dos pixels de antes do traço. */
static void stamp_coverage(PxStroke *s, PxDocument *d, float cx, float cy, float r, float cap) {
    PxLayer *l = &d->layers[s->layer];
    PxRaster *dst = l->pixels;
    float lx = cx - (float)l->x, ly = cy - (float)l->y; /* centro em coordenadas da camada */
    PxRect box = dab_box(lx, ly, r, dst->width, dst->height);
    if (s->mode == PX_PAINT_CLONE || s->mode == PX_PAINT_HISTORY)
        box = px_rect_intersect(box, px_rect(-l->x, -l->y, d->width, d->height));
    if (px_rect_is_empty(box)) return;

    const float flow = s->brush.flow;
    const float cr = px_unit(s->color.r), cg = px_unit(s->color.g), cb = px_unit(s->color.b);

    for (int y = box.y; y < box.y + box.h; ++y) {
        float dy = (float)y + 0.5f - ly;
        for (int x = box.x; x < box.x + box.w; ++x) {
            float tip = tip_at(s, (float)x + 0.5f - lx, dy, r);
            if (tip <= 0.0f) continue;

            const uint8_t *sample = NULL;
            if (s->mode == PX_PAINT_CLONE) {
                int sx = x + s->sample_dx, sy = y + s->sample_dy;
                if (sx < 0 || sy < 0 || sx >= s->base->width || sy >= s->base->height) continue;
                sample = px_raster_at(s->base, sx, sy);
                if (!sample[3]) continue;
            } else if (s->mode == PX_PAINT_PATTERN) {
                if (!s->source) continue;
                int sx = (x + l->x - s->source_x) % s->source->width, sy = (y + l->y - s->source_y) % s->source->height;
                if (sx < 0) sx += s->source->width;
                if (sy < 0) sy += s->source->height;
                sample = px_raster_at(s->source, sx, sy);
                if (!sample[3]) continue;
            }

            float *c = &s->coverage[(size_t)y * (size_t)dst->width + (size_t)x];
            if (*c >= cap) continue;
            *c += (cap - *c) * tip * flow;

            float e = *c * px_doc_selection_weight(d, x + l->x, y + l->y);
            const uint8_t *b = px_raster_at(s->base, x, y);
            uint8_t *o = px_raster_at(dst, x, y);
            float ba = px_unit(b[3]);
            if (s->mode == PX_PAINT_HISTORY) {
                /* volta para a origem, inclusive a transparência: mistura em RGBA pré-multiplicado */
                float before[4], src[4] = {0, 0, 0, 0}, out[4];
                premul(b, before);
                int sx = x + l->x - s->source_x, sy = y + l->y - s->source_y;
                if (s->source && sx >= 0 && sy >= 0 && sx < s->source->width && sy < s->source->height)
                    premul(px_raster_at(s->source, sx, sy), src);
                for (int i = 0; i < 4; ++i) out[i] = before[i] + (src[i] - before[i]) * e;
                put_premul(s, o, out);
                continue;
            }
            switch (s->mode) {
            case PX_PAINT_ERASER: put(s, o, b[0], b[1], b[2], px_byte(ba * (1.0f - e))); continue;
            case PX_PAINT_DODGE:
            case PX_PAINT_BURN:
            case PX_PAINT_SPONGE:
            case PX_PAINT_MARK: {
                if (!b[3]) continue; /* nada a retocar num pixel transparente */
                float rgb[3] = {px_unit(b[0]), px_unit(b[1]), px_unit(b[2])};
                if (s->mode == PX_PAINT_SPONGE) px_sponge_rgb(rgb, e, s->options.saturate);
                else if (s->mode == PX_PAINT_MARK)
                    for (int i = 0; i < 3; ++i) rgb[i] += (0.5f - rgb[i]) * MARK_TINT * e;
                else px_dodge_burn_rgb(rgb, e, s->options.range, s->mode == PX_PAINT_BURN);
                put(s, o, px_byte(rgb[0]), px_byte(rgb[1]), px_byte(rgb[2]), b[3]);
                continue;
            }
            default: break;
            }
            if (sample) e *= px_unit(sample[3]);
            /* tinta "Normal" sobre os pixels de antes do traço */
            float ao = e + ba * (1.0f - e);
            if (ao <= 0.0f) {
                put(s, o, 0, 0, 0, 0);
                continue;
            }
            float kb = ba * (1.0f - e);
            put(s, o, px_byte(((sample ? px_unit(sample[0]) : cr) * e + px_unit(b[0]) * kb) / ao),
                px_byte(((sample ? px_unit(sample[1]) : cg) * e + px_unit(b[1]) * kb) / ao),
                px_byte(((sample ? px_unit(sample[2]) : cb) * e + px_unit(b[2]) * kb) / ao), px_byte(ao));
        }
    }
    mark_dirty(s, px_rect(box.x + l->x, box.y + l->y, box.w, box.h));
}

/* RGBA pré-multiplicado de um pixel de 8 bits. */
static void premul(const uint8_t *p, float out[4]) {
    float a = px_unit(p[3]);
    out[0] = px_unit(p[0]) * a;
    out[1] = px_unit(p[1]) * a;
    out[2] = px_unit(p[2]) * a;
    out[3] = a;
}

static void put_premul(PxStroke *s, uint8_t *o, const float v[4]) {
    float a = px_clamp01(v[3]);
    if (a <= 0.0f) {
        put(s, o, 0, 0, 0, 0);
        return;
    }
    put(s, o, px_byte(v[0] / a), px_byte(v[1] / a), px_byte(v[2] / a), px_byte(a));
}

/* Garante a área de trabalho com `bytes` bytes. */
static uint8_t *scratch(PxStroke *s, size_t bytes) {
    if (bytes > s->scratch_size) {
        free(s->scratch);
        s->scratch = px_malloc(bytes);
        s->scratch_size = bytes;
    }
    return s->scratch;
}

/*
 * Desfoque e nitidez: cada carimbo filtra os pixels atuais sob a ponta (binomial 5×5,
 * em RGBA pré-multiplicado), então passar de novo acumula o efeito.
 */
static void stamp_filter(PxStroke *s, PxDocument *d, float cx, float cy, float r, float cap) {
    PxLayer *l = &d->layers[s->layer];
    PxRaster *dst = l->pixels;
    float lx = cx - (float)l->x, ly = cy - (float)l->y;
    PxRect box = dab_box(lx, ly, r, dst->width, dst->height);
    if (px_rect_is_empty(box)) return;
    PxRect src = px_rect_intersect(px_rect(box.x - 2, box.y - 2, box.w + 4, box.h + 4),
                                   px_rect(0, 0, dst->width, dst->height));
    uint8_t *copy = scratch(s, (size_t)src.w * (size_t)src.h * 4);
    for (int y = 0; y < src.h; ++y)
        memcpy(copy + (size_t)y * (size_t)src.w * 4, px_raster_at(dst, src.x, src.y + y), (size_t)src.w * 4);

    static const float kernel[5] = {1.0f, 4.0f, 6.0f, 4.0f, 1.0f};
    const bool blur = s->mode == PX_PAINT_BLUR;
    const float strength = cap * s->brush.flow * (blur ? BLUR_PER_DAB : SHARPEN_PER_DAB);
    for (int y = box.y; y < box.y + box.h; ++y) {
        float dy = (float)y + 0.5f - ly;
        for (int x = box.x; x < box.x + box.w; ++x) {
            float tip = tip_at(s, (float)x + 0.5f - lx, dy, r);
            if (tip <= 0.0f) continue;
            float e = tip * strength * px_doc_selection_weight(d, x + l->x, y + l->y);
            if (e <= 0.0f) continue;
            float avg[4] = {0, 0, 0, 0}, weight = 0.0f;
            for (int j = -2; j <= 2; ++j) {
                int yy = y + j;
                if (yy < src.y || yy >= src.y + src.h) continue;
                for (int i = -2; i <= 2; ++i) {
                    int xx = x + i;
                    if (xx < src.x || xx >= src.x + src.w) continue;
                    float p[4], w = kernel[i + 2] * kernel[j + 2];
                    premul(copy + ((size_t)(yy - src.y) * (size_t)src.w + (size_t)(xx - src.x)) * 4, p);
                    for (int c = 0; c < 4; ++c) avg[c] += p[c] * w;
                    weight += w;
                }
            }
            for (int c = 0; c < 4; ++c) avg[c] /= weight;
            const uint8_t *cur8 = copy + ((size_t)(y - src.y) * (size_t)src.w + (size_t)(x - src.x)) * 4;
            uint8_t *o = px_raster_at(dst, x, y);
            if (blur) {
                float cur[4];
                premul(cur8, cur);
                for (int c = 0; c < 4; ++c) cur[c] += (avg[c] - cur[c]) * e;
                put_premul(s, o, cur);
            } else {
                if (!cur8[3]) continue;
                /* nitidez: realça a diferença para a média, sem mexer no alfa */
                float rgb[3];
                for (int c = 0; c < 3; ++c) {
                    float mean = avg[3] > 0.0f ? avg[c] / avg[3] : px_unit(cur8[c]);
                    float v = px_unit(cur8[c]);
                    rgb[c] = px_clamp01(v + SHARPEN_GAIN * e * (v - mean));
                }
                put(s, o, px_byte(rgb[0]), px_byte(rgb[1]), px_byte(rgb[2]), cur8[3]);
            }
        }
    }
    mark_dirty(s, px_rect(box.x + l->x, box.y + l->y, box.w, box.h));
}

/*
 * Borrar: a ponta carrega uma amostra (patch) da cor que encontrou. A cada carimbo a
 * amostra recolhe (1 − intensidade) da cor sob ela e deposita-se sobre os pixels atuais.
 */
static void stamp_smudge(PxStroke *s, PxDocument *d, float cx, float cy, float r, float cap) {
    PxLayer *l = &d->layers[s->layer];
    PxRaster *dst = l->pixels;
    float lx = cx - (float)l->x, ly = cy - (float)l->y;
    const int side = s->patch_side, half = side / 2;
    const int px0 = (int)floorf(lx) - half, py0 = (int)floorf(ly) - half; /* canto da amostra na camada */
    const float keep = cap;

    for (int j = 0; j < side; ++j) {
        int y = py0 + j;
        for (int i = 0; i < side; ++i) {
            int x = px0 + i;
            float *p = s->patch + ((size_t)j * (size_t)side + (size_t)i) * 4;
            if (!s->patch_ready && s->options.finger) {
                p[0] = px_unit(s->color.r);
                p[1] = px_unit(s->color.g);
                p[2] = px_unit(s->color.b);
                p[3] = 1.0f;
                continue;
            }
            if (x < 0 || y < 0 || x >= dst->width || y >= dst->height) continue; /* fora: nada a recolher */
            float under[4];
            premul(px_raster_at(dst, x, y), under);
            float mix = s->patch_ready ? 1.0f - keep : 1.0f;
            for (int c = 0; c < 4; ++c) p[c] += (under[c] - p[c]) * mix;
        }
    }
    if (!s->patch_ready) {
        s->patch_ready = true;
        if (!s->options.finger) return; /* o primeiro carimbo só recolhe a cor */
    }

    PxRect box = dab_box(lx, ly, r, dst->width, dst->height);
    box = px_rect_intersect(box, px_rect(px0, py0, side, side));
    if (px_rect_is_empty(box)) return;
    for (int y = box.y; y < box.y + box.h; ++y) {
        float dy = (float)y + 0.5f - ly;
        for (int x = box.x; x < box.x + box.w; ++x) {
            float tip = tip_at(s, (float)x + 0.5f - lx, dy, r);
            if (tip <= 0.0f) continue;
            float e = tip * s->brush.flow * px_doc_selection_weight(d, x + l->x, y + l->y);
            if (e <= 0.0f) continue;
            const float *p = s->patch + ((size_t)(y - py0) * (size_t)side + (size_t)(x - px0)) * 4;
            uint8_t *o = px_raster_at(dst, x, y);
            float cur[4];
            premul(o, cur);
            for (int c = 0; c < 4; ++c) cur[c] += (p[c] - cur[c]) * e;
            put_premul(s, o, cur);
        }
    }
    mark_dirty(s, px_rect(box.x + l->x, box.y + l->y, box.w, box.h));
}

static bool similar_rgb(const uint8_t *p, PxColor8 c, int tolerance) {
    return abs((int)p[0] - (int)c.r) <= tolerance && abs((int)p[1] - (int)c.g) <= tolerance &&
           abs((int)p[2] - (int)c.b) <= tolerance;
}

/*
 * Borracha de fundo e substituição de cor: só os pixels (de antes do traço) parecidos com
 * a amostra entram no carimbo; com "contígua", só os ligados ao centro do carimbo.
 */
static void stamp_match(PxStroke *s, PxDocument *d, float cx, float cy, float r, float cap) {
    PxLayer *l = &d->layers[s->layer];
    PxRaster *dst = l->pixels;
    float lx = cx - (float)l->x, ly = cy - (float)l->y;
    PxRect box = dab_box(lx, ly, r, dst->width, dst->height);
    if (px_rect_is_empty(box)) return;
    const int ix = (int)floorf(lx), iy = (int)floorf(ly);
    const bool center_inside = ix >= 0 && iy >= 0 && ix < dst->width && iy < dst->height;
    if (!s->has_sample || !s->options.sample_once) {
        if (!center_inside) return;
        const uint8_t *p = px_raster_at(s->base, ix, iy);
        if (!p[3]) return; /* nada a amostrar num pixel transparente */
        s->sample = px_rgba(p[0], p[1], p[2], 255);
        s->has_sample = true;
    }
    const int tol = s->options.tolerance;
    const size_t n = (size_t)box.w * (size_t)box.h;
    uint8_t *match = scratch(s, n);
    for (int y = 0; y < box.h; ++y)
        for (int x = 0; x < box.w; ++x) {
            const uint8_t *p = px_raster_at(s->base, box.x + x, box.y + y);
            bool ok = p[3] && similar_rgb(p, s->sample, tol);
            if (ok && s->options.protect_fg && s->mode == PX_PAINT_BG_ERASE && similar_rgb(p, s->color, tol)) ok = false;
            if (ok && tip_at(s, (float)(box.x + x) + 0.5f - lx, (float)(box.y + y) + 0.5f - ly, r) <= 0.0f) ok = false;
            match[(size_t)y * (size_t)box.w + (size_t)x] = ok ? 1 : 0;
        }
    if (s->options.contiguous) {
        /* preenchimento a partir do centro: 2 = alcançado */
        if (!center_inside || ix < box.x || iy < box.y || ix >= box.x + box.w || iy >= box.y + box.h) return;
        int *queue = px_malloc(n * sizeof(int));
        size_t head = 0, tail = 0;
        int start = (iy - box.y) * box.w + (ix - box.x);
        if (match[start] == 1) {
            match[start] = 2;
            queue[tail++] = start;
        }
        while (head < tail) {
            int i = queue[head++], x = i % box.w, y = i / box.w;
            const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
            for (int k = 0; k < 4; ++k) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= box.w || ny[k] >= box.h) continue;
                int j = ny[k] * box.w + nx[k];
                if (match[j] == 1) {
                    match[j] = 2;
                    queue[tail++] = j;
                }
            }
        }
        free(queue);
        for (size_t i = 0; i < n; ++i) match[i] = match[i] == 2;
    }

    const float flow = s->brush.flow;
    const float fg[3] = {px_unit(s->color.r), px_unit(s->color.g), px_unit(s->color.b)};
    for (int y = box.y; y < box.y + box.h; ++y) {
        float dy = (float)y + 0.5f - ly;
        for (int x = box.x; x < box.x + box.w; ++x) {
            if (!match[(size_t)(y - box.y) * (size_t)box.w + (size_t)(x - box.x)]) continue;
            float tip = tip_at(s, (float)x + 0.5f - lx, dy, r);
            float *c = &s->coverage[(size_t)y * (size_t)dst->width + (size_t)x];
            if (*c >= cap) continue;
            *c += (cap - *c) * tip * flow;
            float e = *c * px_doc_selection_weight(d, x + l->x, y + l->y);
            const uint8_t *b = px_raster_at(s->base, x, y);
            uint8_t *o = px_raster_at(dst, x, y);
            if (s->mode == PX_PAINT_BG_ERASE) {
                put(s, o, b[0], b[1], b[2], px_byte(px_unit(b[3]) * (1.0f - e)));
            } else {
                float base[3] = {px_unit(b[0]), px_unit(b[1]), px_unit(b[2])}, colored[3];
                px_blend_rgb(PX_BLEND_COLOR, base, fg, colored);
                put(s, o, px_byte(base[0] + (colored[0] - base[0]) * e), px_byte(base[1] + (colored[1] - base[1]) * e),
                    px_byte(base[2] + (colored[2] - base[2]) * e), b[3]);
            }
        }
    }
    mark_dirty(s, px_rect(box.x + l->x, box.y + l->y, box.w, box.h));
}

static void stamp_one(PxStroke *s, PxDocument *d, float cx, float cy, float r, float cap) {
    if (s->target_mask) {
        stamp_mask(s, d, cx, cy, r, cap);
        return;
    }
    switch (s->mode) {
    case PX_PAINT_BLUR:
    case PX_PAINT_SHARPEN: stamp_filter(s, d, cx, cy, r, cap); break;
    case PX_PAINT_SMUDGE: stamp_smudge(s, d, cx, cy, r, cap); break;
    case PX_PAINT_BG_ERASE:
    case PX_PAINT_COLOR_REPLACE: stamp_match(s, d, cx, cy, r, cap); break;
    default: stamp_coverage(s, d, cx, cy, r, cap); break;
    }
}

/* Um carimbo e, com simetria, as cópias espelhadas (a ponta espelha junto). */
static void stamp(PxStroke *s, PxDocument *d, float cx, float cy, float pressure) {
    float r = dab_radius(s, pressure), cap = dab_cap(s, pressure);
    if (cap <= 0.0f) return;
    for (int m = 0; m < 4; ++m) {
        const bool mx = m & 1, my = m & 2;
        if ((mx && !(s->symmetry & PX_SYMMETRY_VERTICAL)) || (my && !(s->symmetry & PX_SYMMETRY_HORIZONTAL))) continue;
        s->flip_x = mx ? -1.0f : 1.0f;
        s->flip_y = my ? -1.0f : 1.0f;
        stamp_one(s, d, mx ? 2.0f * s->sym_cx - cx : cx, my ? 2.0f * s->sym_cy - cy : cy, r, cap);
    }
    s->flip_x = s->flip_y = 1.0f;
}

/* ---------------------------------------------------------------------------
 * Percurso
 * ------------------------------------------------------------------------- */

/* Leva a ponta até (x, y), pondo carimbos a cada espaçamento e interpolando a pressão. */
static void move_to(PxStroke *s, PxDocument *d, float x, float y, float pressure) {
    if (!s->has_last) {
        stamp(s, d, x, y, pressure);
        s->last_x = x;
        s->last_y = y;
        s->last_pressure = pressure;
        s->carry = 0.0f;
        s->has_last = true;
        return;
    }
    float dx = x - s->last_x, dy = y - s->last_y, p0 = s->last_pressure;
    float dist = sqrtf(dx * dx + dy * dy);
    /* com pressão no tamanho, o espaçamento acompanha a ponta menor do trecho */
    float step = px_maxf(1.0f, 2.0f * dab_radius(s, px_minf(p0, pressure)) * s->brush.spacing);
    if (dist > 0.0f) {
        /* carry = distância percorrida desde o último carimbo */
        float t = step - s->carry;
        while (t <= dist) {
            float u = t / dist;
            stamp(s, d, s->last_x + dx * u, s->last_y + dy * u, p0 + (pressure - p0) * u);
            t += step;
        }
        s->carry = dist - (t - step);
    }
    s->last_x = x;
    s->last_y = y;
    s->last_pressure = pressure;
}

void px_stroke_to_pressure(PxStroke *s, PxDocument *d, float x, float y, float pressure) {
    if (!s->active || !isfinite(x) || !isfinite(y)) return;
    pressure = isfinite(pressure) ? px_clamp01(pressure) : 1.0f;
    s->target_x = x;
    s->target_y = y;
    s->target_pressure = pressure;
    s->has_target = true;
    if (s->lag_radius <= 0.0f || !s->has_last) {
        move_to(s, d, x, y, pressure);
        return;
    }
    /* suavização: a ponta só anda o que passar do raio, como puxada por uma corda */
    float dx = x - s->last_x, dy = y - s->last_y;
    float dist = sqrtf(dx * dx + dy * dy);
    if (dist <= s->lag_radius) return;
    float f = (dist - s->lag_radius) / dist;
    move_to(s, d, s->last_x + dx * f, s->last_y + dy * f, pressure);
}

void px_stroke_to(PxStroke *s, PxDocument *d, float x, float y) { px_stroke_to_pressure(s, d, x, y, 1.0f); }

void px_stroke_catch_up(PxStroke *s, PxDocument *d) {
    if (s->active && s->has_target && s->has_last) move_to(s, d, s->target_x, s->target_y, s->target_pressure);
}

void px_stroke_end(PxStroke *s) {
    px_raster_release(s->base);
    px_mask_release(s->base_mask);
    free(s->coverage);
    free(s->patch);
    free(s->scratch);
    px_raster_release(s->source);
    px_mask_release(s->tip);
    memset(s, 0, sizeof *s);
}

PxRect px_stroke_take_dirty(PxStroke *s) {
    PxRect r = s->dirty;
    s->dirty = px_rect(0, 0, 0, 0);
    return r;
}
