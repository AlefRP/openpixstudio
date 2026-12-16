/*
 * px_style.c — estilos de camada (especificacao/23). Regras de cada efeito na
 * ficha; aqui, a forma da camada vira planos float sobre a "área de trabalho"
 * (a área composta mais o alcance do estilo, recortada à camada mais o alcance),
 * para que o resultado num ponto dependa só da vizinhança dele — a composição por
 * região continua igual à do documento inteiro.
 */
#include "px_style.h"
#include "px_blur.h"
#include "px_composite.h"
#include "px_document.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *const k_ids[PX_STYLE_COUNT] = {
    "drop_shadow", "inner_shadow", "outer_glow", "inner_glow", "bevel",
    "satin",       "color_overlay", "gradient_overlay", "stroke",
};
static const char *const k_names[PX_STYLE_COUNT] = {
    "Sombra projetada", "Sombra interna", "Brilho externo",          "Brilho interno", "Chanfro e relevo",
    "Cetim",            "Sobreposição de cores", "Sobreposição de degradê", "Traçado",
};

const char *px_style_id(PxStyleKind kind) { return (unsigned)kind < PX_STYLE_COUNT ? k_ids[kind] : ""; }
const char *px_style_name(PxStyleKind kind) { return (unsigned)kind < PX_STYLE_COUNT ? k_names[kind] : ""; }

/* ---------------------------------------------------------------------------
 * Padrões, comparação e alcance
 * ------------------------------------------------------------------------- */

void px_style_fx_default(PxStyleKind kind, PxStyleFx *fx) {
    memset(fx, 0, sizeof *fx);
    fx->blend = PX_BLEND_NORMAL;
    fx->blend2 = PX_BLEND_MULTIPLY;
    fx->opacity = 0.75f;
    fx->opacity2 = 0.75f;
    fx->color = px_rgba(0, 0, 0, 255);
    fx->color2 = px_rgba(0, 0, 0, 255);
    fx->angle = 120.0f;
    fx->size = 5.0f;
    fx->depth = 1.0f;
    fx->altitude = 30.0f;
    switch (kind) {
    case PX_STYLE_DROP_SHADOW:
    case PX_STYLE_INNER_SHADOW:
        fx->blend = PX_BLEND_MULTIPLY;
        fx->opacity = 0.5f;
        fx->distance = 5.0f;
        break;
    case PX_STYLE_OUTER_GLOW:
    case PX_STYLE_INNER_GLOW:
        fx->blend = PX_BLEND_SCREEN;
        fx->color = px_rgba(255, 255, 190, 255);
        break;
    case PX_STYLE_BEVEL:
        fx->blend = PX_BLEND_SCREEN;
        fx->color = px_rgba(255, 255, 255, 255);
        break;
    case PX_STYLE_SATIN:
        fx->blend = PX_BLEND_MULTIPLY;
        fx->opacity = 0.5f;
        fx->angle = 19.0f;
        fx->distance = 11.0f;
        fx->size = 14.0f;
        fx->invert = true;
        break;
    case PX_STYLE_COLOR_OVERLAY:
        fx->opacity = 1.0f;
        fx->color = px_rgba(255, 0, 0, 255);
        fx->size = 0.0f;
        break;
    case PX_STYLE_GRADIENT_OVERLAY:
        fx->opacity = 1.0f;
        fx->color2 = px_rgba(255, 255, 255, 255);
        fx->angle = 90.0f;
        fx->size = 100.0f; /* escala, % */
        break;
    case PX_STYLE_STROKE:
        fx->opacity = 1.0f;
        fx->size = 3.0f;
        fx->variant = PX_STYLE_STROKE_OUTSIDE;
        break;
    default: break;
    }
}

void px_style_init(PxLayerStyle *s) {
    memset(s, 0, sizeof *s);
    s->fill_opacity = 1.0f;
    for (int i = 0; i < 2; ++i) {
        s->blend_if[i][2] = 255;
        s->blend_if[i][3] = 255;
    }
    for (int k = 0; k < PX_STYLE_COUNT; ++k) px_style_fx_default((PxStyleKind)k, &s->fx[k]);
}

static bool blend_if_neutral(const PxLayerStyle *s) {
    for (int i = 0; i < 2; ++i)
        if (s->blend_if[i][1] > 0 || s->blend_if[i][2] < 255) return false;
    return true;
}

bool px_style_active(const PxLayerStyle *s) {
    if (!s) return false;
    if (s->fill_opacity < 1.0f || !blend_if_neutral(s)) return true;
    for (int k = 0; k < PX_STYLE_COUNT; ++k)
        if (s->fx[k].enabled) return true;
    return false;
}

bool px_style_equal(const PxLayerStyle *a, const PxLayerStyle *b) {
    if (!a || !b) return a == b;
    float va[PX_STYLE_VALUES], vb[PX_STYLE_VALUES];
    px_style_to_values(a, va);
    px_style_to_values(b, vb);
    return memcmp(va, vb, sizeof va) == 0;
}

int px_style_reach(const PxLayerStyle *s) {
    if (!px_style_active(s)) return 0;
    float reach = 0.0f;
    for (int k = 0; k < PX_STYLE_COUNT; ++k) {
        const PxStyleFx *fx = &s->fx[k];
        if (!fx->enabled) continue;
        float r = 0.0f;
        switch (k) {
        case PX_STYLE_DROP_SHADOW:
        case PX_STYLE_INNER_SHADOW:
        case PX_STYLE_SATIN: r = fx->distance + fx->size; break;
        case PX_STYLE_OUTER_GLOW:
        case PX_STYLE_INNER_GLOW:
        case PX_STYLE_STROKE: r = fx->size; break;
        case PX_STYLE_BEVEL: /* rampa (tamanho) + desfoque da altura (3σ, σ = suavizar + tamanho/4) */
            r = 1.75f * fx->size + 3.0f * fx->soften + 4.0f;
            break;
        default: break; /* sobreposições: só dentro da forma */
        }
        reach = px_maxf(reach, r);
    }
    /* desfoque de três caixas: até 3σ + 3 (σ = tamanho/3); bilinear e gradiente: +2 */
    return reach > 0.0f ? (int)ceilf(reach) + 8 : 0;
}

/* ---------------------------------------------------------------------------
 * Forma em números
 * ------------------------------------------------------------------------- */

void px_style_to_values(const PxLayerStyle *s, float out[PX_STYLE_VALUES]) {
    out[0] = s->fill_opacity;
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 4; ++j) out[1 + i * 4 + j] = s->blend_if[i][j];
    for (int k = 0; k < PX_STYLE_COUNT; ++k) {
        const PxStyleFx *fx = &s->fx[k];
        float *v = out + PX_STYLE_HEAD_VALUES + k * PX_STYLE_FX_VALUES;
        v[0] = fx->enabled ? 1.0f : 0.0f;
        v[1] = (float)fx->blend;
        v[2] = fx->opacity;
        v[3] = fx->color.r;
        v[4] = fx->color.g;
        v[5] = fx->color.b;
        v[6] = fx->color2.r;
        v[7] = fx->color2.g;
        v[8] = fx->color2.b;
        v[9] = fx->angle;
        v[10] = fx->distance;
        v[11] = fx->spread;
        v[12] = fx->size;
        v[13] = (float)fx->variant;
        v[14] = fx->depth;
        v[15] = fx->altitude;
        v[16] = fx->opacity2;
        v[17] = (float)fx->blend2;
        v[18] = fx->invert ? 1.0f : 0.0f;
        v[19] = fx->soften;
    }
}

static bool in_range(float v, float lo, float hi) { return isfinite(v) && v >= lo && v <= hi; }
static bool is_whole(float v, float lo, float hi) { return in_range(v, lo, hi) && v == floorf(v); }

static int variant_count(int kind) {
    switch (kind) {
    case PX_STYLE_INNER_GLOW: return 2;
    case PX_STYLE_BEVEL: return 4;
    case PX_STYLE_GRADIENT_OVERLAY: return 5;
    case PX_STYLE_STROKE: return 3;
    default: return 1;
    }
}

bool px_style_from_values(PxLayerStyle *s, const float *v, int count) {
    if (!s || !v || count < PX_STYLE_VALUES) return false;
    for (int i = 0; i < PX_STYLE_VALUES; ++i)
        if (!isfinite(v[i])) return false;
    PxLayerStyle r;
    px_style_init(&r);
    if (!in_range(v[0], 0.0f, 1.0f)) return false;
    r.fill_opacity = v[0];
    for (int i = 0; i < 2; ++i) {
        const float *b = v + 1 + i * 4;
        for (int j = 0; j < 4; ++j)
            if (!is_whole(b[j], 0.0f, 255.0f)) return false;
        if (b[0] > b[1] || b[2] > b[3]) return false;
        for (int j = 0; j < 4; ++j) r.blend_if[i][j] = (uint8_t)b[j];
    }
    for (int k = 0; k < PX_STYLE_COUNT; ++k) {
        const float *f = v + PX_STYLE_HEAD_VALUES + k * PX_STYLE_FX_VALUES;
        PxStyleFx *fx = &r.fx[k];
        const float max_blend = (float)(PX_BLEND_COUNT - 1);
        const bool gradient = k == PX_STYLE_GRADIENT_OVERLAY;
        if (!is_whole(f[0], 0, 1) || !is_whole(f[1], 0, max_blend) || !in_range(f[2], 0, 1) ||
            !is_whole(f[13], 0, (float)(variant_count(k) - 1)) || !is_whole(f[17], 0, max_blend) ||
            !is_whole(f[18], 0, 1) || !in_range(f[9], -360, 360) || !in_range(f[10], 0, 1000) ||
            !in_range(f[11], 0, 1) || !in_range(f[12], gradient ? 10.0f : 0.0f, gradient ? 150.0f : 250.0f) ||
            !in_range(f[14], 0.01f, 10) || !in_range(f[15], 0, 90) || !in_range(f[16], 0, 1) || !in_range(f[19], 0, 16))
            return false;
        for (int c = 3; c <= 8; ++c)
            if (!is_whole(f[c], 0, 255)) return false;
        fx->enabled = f[0] != 0.0f;
        fx->blend = (PxBlendMode)(int)f[1];
        fx->opacity = f[2];
        fx->color = px_rgba((uint8_t)f[3], (uint8_t)f[4], (uint8_t)f[5], 255);
        fx->color2 = px_rgba((uint8_t)f[6], (uint8_t)f[7], (uint8_t)f[8], 255);
        fx->angle = f[9];
        fx->distance = f[10];
        fx->spread = f[11];
        fx->size = f[12];
        fx->variant = (int)f[13];
        fx->depth = f[14];
        fx->altitude = f[15];
        fx->opacity2 = f[16];
        fx->blend2 = (PxBlendMode)(int)f[17];
        fx->invert = f[18] != 0.0f;
        fx->soften = f[19];
    }
    *s = r;
    return true;
}

/* ---------------------------------------------------------------------------
 * Transformada de distância (Felzenszwalb e Huttenlocher, 2004)
 * ------------------------------------------------------------------------- */

/* d[q] = min_p (q − p)² + f[p] — envelope inferior das parábolas. */
static void edt_1d(const double *f, int n, double *d, int *v, double *z) {
    int k = 0;
    v[0] = 0;
    z[0] = -1e300;
    z[1] = 1e300;
    for (int q = 1; q < n; ++q) {
        double s = ((f[q] + (double)q * q) - (f[v[k]] + (double)v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        while (s <= z[k]) {
            --k;
            s = ((f[q] + (double)q * q) - (f[v[k]] + (double)v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        }
        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = 1e300;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < q) ++k;
        d[q] = (double)(q - v[k]) * (q - v[k]) + f[v[k]];
    }
}

void px_distance_transform(const uint8_t *inside, int w, int h, float cap, float *out) {
    const double big = 4.0 * ((double)cap + 2.0) * ((double)cap + 2.0); /* "infinito" acima de qualquer distância útil */
    const int n = px_maxi(w, h);
#pragma omp parallel
    {
        double *f = px_malloc((size_t)n * sizeof(double)), *d = px_malloc((size_t)n * sizeof(double));
        double *z = px_malloc((size_t)(n + 1) * sizeof(double));
        int *v = px_malloc((size_t)n * sizeof(int));
#pragma omp for schedule(static)
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y) f[y] = inside[(size_t)y * w + x] ? 0.0 : big;
            edt_1d(f, h, d, v, z);
            for (int y = 0; y < h; ++y) out[(size_t)y * w + x] = (float)(d[y] < big ? d[y] : big);
        }
#pragma omp for schedule(static)
        for (int y = 0; y < h; ++y) {
            float *row = out + (size_t)y * w;
            for (int x = 0; x < w; ++x) f[x] = row[x];
            edt_1d(f, w, d, v, z);
            for (int x = 0; x < w; ++x) row[x] = px_minf((float)sqrt(d[x] < big ? d[x] : big), cap);
        }
        free(v);
        free(z);
        free(d);
        free(f);
    }
}

/* ---------------------------------------------------------------------------
 * Planos da forma sobre a área de trabalho
 * ------------------------------------------------------------------------- */

typedef struct Ctx {
    const PxLayerStyle *s;
    const PxLayer *l;
    PxRect area, work, bounds;
    float cap;
    float *alpha;        /* forma: alfa × máscara, 0..1 */
    float *d_out, *d_in; /* distância até dentro / até fora (sob demanda) */
    float *hi, *sh;      /* luz e sombra do chanfro (sob demanda) */
} Ctx;

static size_t plane_size(const Ctx *c) { return (size_t)c->work.w * (size_t)c->work.h; }
static float *plane_new(const Ctx *c) { return px_malloc(plane_size(c) * sizeof(float)); }
static float *plane_copy(const Ctx *c, const float *src) {
    float *p = plane_new(c);
    memcpy(p, src, plane_size(c) * sizeof(float));
    return p;
}
static void blur(const Ctx *c, float *p, float sigma) {
    if (sigma >= 0.1f) px_blur_gaussian(p, c->work.w, c->work.h, 1, sigma);
}

PxRect px_style_bounds(const PxLayer *l) {
    PxRect content;
    if (l->style && l->style->fx[PX_STYLE_GRADIENT_OVERLAY].enabled && l->pixels &&
        px_raster_content_bounds(l->pixels, &content))
        return px_rect(content.x + l->x, content.y + l->y, content.w, content.h);
    return px_layer_rect(l);
}

static PxRect expand(PxRect r, int by) { return px_rect(r.x - by, r.y - by, r.w + 2 * by, r.h + 2 * by); }

static bool prepare(Ctx *c, const PxLayer *l, PxRect bounds, PxRect area) {
    memset(c, 0, sizeof *c);
    c->s = l->style;
    c->l = l;
    c->area = area;
    c->bounds = bounds;
    int reach = px_style_reach(l->style);
    PxRect lr = px_layer_rect(l);
    c->work = px_rect_intersect(expand(area, reach), expand(lr, reach));
    if (px_rect_is_empty(c->work) || px_rect_is_empty(px_rect_intersect(c->work, area))) return false;
    c->cap = (float)reach + 4.0f;
    c->alpha = plane_new(c);
    const PxRect w = c->work;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < w.h; ++y)
        for (int x = 0; x < w.w; ++x) {
            int lx = w.x + x - l->x, ly = w.y + y - l->y;
            float a = 0.0f;
            if (lx >= 0 && ly >= 0 && lx < l->pixels->width && ly < l->pixels->height)
                a = px_unit(px_raster_at(l->pixels, lx, ly)[3]) * px_layer_mask_weight(l, lx, ly);
            c->alpha[(size_t)y * w.w + x] = a;
        }
    return true;
}

static void release(Ctx *c) {
    free(c->alpha);
    free(c->d_out);
    free(c->d_in);
    free(c->hi);
    free(c->sh);
}

/* Distância de cada pixel ao lado `want_inside` da forma (limiar 0,5). */
static float *distance_to(const Ctx *c, bool want_inside) {
    size_t n = plane_size(c);
    uint8_t *sites = px_malloc(n);
    for (size_t i = 0; i < n; ++i) sites[i] = (uint8_t)((c->alpha[i] >= 0.5f) == want_inside);
    float *d = plane_new(c);
    px_distance_transform(sites, c->work.w, c->work.h, c->cap, d);
    free(sites);
    return d;
}
static const float *dist_out(Ctx *c) {
    if (!c->d_out) c->d_out = distance_to(c, true);
    return c->d_out;
}
static const float *dist_in(Ctx *c) {
    if (!c->d_in) c->d_in = distance_to(c, false);
    return c->d_in;
}

/*
 * Sombras: a forma espalhada por spread·tamanho e desfocada pelo resto (σ = resto/3), com
 * meia cobertura na borda. Brilhos: cheios na borda e nulos a `tamanho` dela — a forma cresce
 * tamanho·(1 + spread)/2 e o desfoque (σ = tamanho·(1 − spread)/6) leva os últimos 3σ a zero.
 */
static void matte_extent(const PxStyleFx *fx, bool glow, float *grow, float *sigma) {
    const float size = fx->size;
    *grow = glow ? size * (0.5f + 0.5f * fx->spread) : fx->spread * size;
    *sigma = glow ? size * (1.0f - fx->spread) / 6.0f : size * (1.0f - fx->spread) / 3.0f;
}

static float *outer_matte(Ctx *c, const PxStyleFx *fx, bool glow) {
    float *m = plane_copy(c, c->alpha), grow, sigma;
    matte_extent(fx, glow, &grow, &sigma);
    if (grow > 0.0f) {
        const float *d = dist_out(c);
        for (size_t i = 0; i < plane_size(c); ++i) m[i] = px_maxf(m[i], px_clamp01(grow + 0.5f - d[i]));
    }
    blur(c, m, sigma);
    return m;
}

/* Matte interno: o lado de fora contraído para dentro (choke) e desfocado. */
static float *inner_matte(Ctx *c, const PxStyleFx *fx, bool glow) {
    float *m = plane_new(c), grow, sigma;
    matte_extent(fx, glow, &grow, &sigma);
    const float *d = grow > 0.0f ? dist_in(c) : NULL;
    for (size_t i = 0; i < plane_size(c); ++i) {
        float v = 1.0f - c->alpha[i];
        m[i] = d ? px_maxf(v, px_clamp01(grow + 0.5f - d[i])) : v;
    }
    blur(c, m, sigma);
    return m;
}

/* Valor bilinear do plano no ponto (x, y) da área de trabalho (centros em inteiros). */
static float sample(const Ctx *c, const float *p, float x, float y) {
    const int w = c->work.w, h = c->work.h;
    float fx = floorf(x), fy = floorf(y);
    int x0 = (int)fx, y0 = (int)fy;
    float tx = x - fx, ty = y - fy;
    int xa = px_clampi(x0, 0, w - 1), xb = px_clampi(x0 + 1, 0, w - 1);
    int ya = px_clampi(y0, 0, h - 1), yb = px_clampi(y0 + 1, 0, h - 1);
    float top = p[(size_t)ya * w + xa] + (p[(size_t)ya * w + xb] - p[(size_t)ya * w + xa]) * tx;
    float bottom = p[(size_t)yb * w + xa] + (p[(size_t)yb * w + xb] - p[(size_t)yb * w + xa]) * tx;
    return top + (bottom - top) * ty;
}

/* Deslocamento da sombra: oposto à luz que vem do ângulo. */
static void shadow_offset(const PxStyleFx *fx, float *dx, float *dy) {
    float a = fx->angle * (float)M_PI / 180.0f;
    *dx = -fx->distance * cosf(a);
    *dy = fx->distance * sinf(a);
}

/* Luz (hi) e sombra (sh) do chanfro, 0..1, pela normal de um mapa de altura. */
static void bevel_shading(Ctx *c) {
    if (c->hi) return;
    const PxStyleFx *fx = &c->s->fx[PX_STYLE_BEVEL];
    const float size = px_maxf(1.0f, fx->size);
    const float *din = dist_in(c), *dout = dist_out(c);
    const size_t n = plane_size(c);
    float *height = plane_new(c);
    for (size_t i = 0; i < n; ++i) {
        float inner = px_clamp01(din[i] / size), outer = 1.0f - px_clamp01(dout[i] / size), h;
        switch (fx->variant) {
        case PX_BEVEL_OUTER: h = outer; break;
        case PX_BEVEL_EMBOSS: h = px_clamp01(0.5f + (din[i] - dout[i]) / (2.0f * size)); break;
        case PX_BEVEL_PILLOW: h = inner - (dout[i] > 0.0f ? outer : 0.0f); break;
        default: h = inner; break;
        }
        height[i] = h * size * fx->depth * (fx->invert ? -1.0f : 1.0f);
    }
    /* a distância vem de uma forma binária: sem este desfoque as normais formam raios na rampa */
    blur(c, height, fx->soften + px_maxf(1.0f, size * 0.25f));
    const float alt = fx->altitude * (float)M_PI / 180.0f, ang = fx->angle * (float)M_PI / 180.0f;
    const float light[3] = {cosf(alt) * cosf(ang), -cosf(alt) * sinf(ang), sinf(alt)}, flat = light[2];
    const int w = c->work.w, h = c->work.h;
    c->hi = plane_new(c);
    c->sh = plane_new(c);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float gx = (height[(size_t)y * w + px_mini(x + 1, w - 1)] - height[(size_t)y * w + px_maxi(x - 1, 0)]) * 0.5f;
            float gy = (height[(size_t)px_mini(y + 1, h - 1) * w + x] - height[(size_t)px_maxi(y - 1, 0) * w + x]) * 0.5f;
            float len = sqrtf(gx * gx + gy * gy + 1.0f);
            float ndl = (-gx * light[0] - gy * light[1] + light[2]) / len;
            size_t i = (size_t)y * w + x;
            c->hi[i] = flat < 0.999f ? px_clamp01((ndl - flat) / (1.0f - flat)) : 0.0f;
            c->sh[i] = flat > 1e-3f ? px_clamp01((flat - ndl) / flat) : px_clamp01(-ndl);
        }
    free(height);
}

/* ---------------------------------------------------------------------------
 * Etapa 1: efeitos de fora, direto sobre o que está abaixo
 * ------------------------------------------------------------------------- */

static void blend_into(uint8_t *p, const float color[3], float alpha, PxBlendMode mode, bool atop) {
    if (alpha <= 0.0f) return;
    if (mode == PX_BLEND_DISSOLVE) mode = PX_BLEND_NORMAL;
    if (atop) { /* recortado pela base: muda a cor onde já há pixels, o alfa fica */
        if (p[3] == 0) return;
        const float ab = px_unit(p[3]), base[3] = {px_unit(p[0]), px_unit(p[1]), px_unit(p[2])};
        float mixed[3];
        px_blend_rgb(mode, base, color, mixed);
        for (int c = 0; c < 3; ++c) {
            float result = (1.0f - ab) * color[c] + ab * mixed[c];
            p[c] = px_byte(base[c] + (result - base[c]) * alpha);
        }
        return;
    }
    float acc[4] = {px_unit(p[0]), px_unit(p[1]), px_unit(p[2]), px_unit(p[3])};
    const float src[4] = {color[0], color[1], color[2], alpha};
    px_blend_over(mode, acc, src);
    for (int c = 0; c < 4; ++c) p[c] = px_byte(acc[c]);
}

static void unit_color(PxColor8 c, float out[3]) {
    out[0] = px_unit(c.r);
    out[1] = px_unit(c.g);
    out[2] = px_unit(c.b);
}

/* Desenha em acc a cobertura `cover(i)` (índice na área de trabalho) de uma cor. */
static void paint_outer(Ctx *c, PxRaster *acc, bool atop, const float *plane, float dx, float dy, bool knockout,
                        PxColor8 color, float alpha, PxBlendMode mode) {
    float rgb[3];
    unit_color(color, rgb);
    PxRect r = px_rect_intersect(c->work, c->area);
#pragma omp parallel for schedule(static)
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            int wx = x - c->work.x, wy = y - c->work.y;
            float cover = dx == 0.0f && dy == 0.0f ? plane[(size_t)wy * c->work.w + wx]
                                                   : sample(c, plane, (float)wx - dx, (float)wy - dy);
            if (knockout) cover *= 1.0f - c->alpha[(size_t)wy * c->work.w + wx];
            blend_into(px_raster_at(acc, x - c->area.x, y - c->area.y), rgb, cover * alpha, mode, atop);
        }
}

static void draw_outer(Ctx *c, PxRaster *acc, bool atop, float opacity) {
    const PxLayerStyle *s = c->s;
    const PxStyleFx *fx = &s->fx[PX_STYLE_DROP_SHADOW];
    if (fx->enabled && fx->opacity > 0.0f) {
        float *m = outer_matte(c, fx, false), dx, dy;
        shadow_offset(fx, &dx, &dy);
        paint_outer(c, acc, atop, m, dx, dy, true, fx->color, fx->opacity * opacity, fx->blend);
        free(m);
    }
    fx = &s->fx[PX_STYLE_OUTER_GLOW];
    if (fx->enabled && fx->opacity > 0.0f) {
        float *m = outer_matte(c, fx, true);
        paint_outer(c, acc, atop, m, 0.0f, 0.0f, false, fx->color, fx->opacity * opacity, fx->blend);
        free(m);
    }
    fx = &s->fx[PX_STYLE_BEVEL];
    if (fx->enabled && fx->variant != PX_BEVEL_INNER) {
        bevel_shading(c);
        /* só a parte de fora da forma: o lado de dentro entra no corpo */
        paint_outer(c, acc, atop, c->sh, 0.0f, 0.0f, true, fx->color2, fx->opacity2 * opacity, fx->blend2);
        paint_outer(c, acc, atop, c->hi, 0.0f, 0.0f, true, fx->color, fx->opacity * opacity, fx->blend);
    }
}

/* ---------------------------------------------------------------------------
 * Etapa 2: o corpo
 * ------------------------------------------------------------------------- */

static void gradient_color(const Ctx *c, const PxStyleFx *fx, float x, float y, float out[3]) {
    const PxRect b = c->bounds;
    const float cx = (float)b.x + (float)b.w * 0.5f, cy = (float)b.y + (float)b.h * 0.5f;
    const float scale = px_clampf(fx->size, 10.0f, 150.0f) / 100.0f, a = fx->angle * (float)M_PI / 180.0f;
    const float ux = cosf(a), uy = -sinf(a), dx = x - cx, dy = y - cy;
    const float along = dx * ux + dy * uy, across = -dx * uy + dy * ux;
    const float extent = px_maxf(0.5f, (fabsf(ux) * (float)b.w + fabsf(uy) * (float)b.h) * 0.5f * scale);
    float t;
    switch (fx->variant) {
    case PX_STYLE_GRAD_RADIAL:
        t = sqrtf(dx * dx + dy * dy) / px_maxf(0.5f, 0.5f * hypotf((float)b.w, (float)b.h) * scale);
        break;
    case PX_STYLE_GRAD_ANGLE: {
        float turns = (atan2f(-dy, dx) - a) / (2.0f * (float)M_PI);
        t = turns - floorf(turns);
        break;
    }
    case PX_STYLE_GRAD_REFLECTED: t = fabsf(along) / extent; break;
    case PX_STYLE_GRAD_DIAMOND: t = (fabsf(along) + fabsf(across)) / extent; break;
    default: t = 0.5f + along / (2.0f * extent); break;
    }
    t = px_clamp01(fx->invert ? 1.0f - t : t);
    float c0[3], c1[3];
    unit_color(fx->color, c0);
    unit_color(fx->color2, c1);
    for (int k = 0; k < 3; ++k) out[k] = c0[k] + (c1[k] - c0[k]) * t;
}

/* Um efeito por cima da pilha (cor, alfa relativo à forma). */
static void stack(float acc[4], const float color[3], float alpha, PxBlendMode mode) {
    if (alpha <= 0.0f) return;
    if (mode == PX_BLEND_DISSOLVE) mode = PX_BLEND_NORMAL;
    const float src[4] = {color[0], color[1], color[2], px_clamp01(alpha)};
    px_blend_over(mode, acc, src);
}

static PxRaster *draw_body(Ctx *c) {
    const PxLayerStyle *s = c->s;
    const PxLayer *l = c->l;
    const PxStyleFx *fx = s->fx;
    PxRaster *body = px_raster_new(c->area.w, c->area.h);
    /* planos de cada efeito ligado */
    const PxStyleFx *ins = &fx[PX_STYLE_INNER_SHADOW], *ing = &fx[PX_STYLE_INNER_GLOW], *sat = &fx[PX_STYLE_SATIN];
    const PxStyleFx *stroke = &fx[PX_STYLE_STROKE], *bevel = &fx[PX_STYLE_BEVEL];
    float *inner_shadow = ins->enabled ? inner_matte(c, ins, false) : NULL;
    float *inner_glow = ing->enabled ? inner_matte(c, ing, true) : NULL;
    float *satin = NULL;
    if (sat->enabled) {
        satin = plane_copy(c, c->alpha);
        blur(c, satin, sat->size / 3.0f);
    }
    float ishadow_dx = 0, ishadow_dy = 0, satin_dx = 0, satin_dy = 0;
    shadow_offset(ins, &ishadow_dx, &ishadow_dy);
    shadow_offset(sat, &satin_dx, &satin_dy);
    float stroke_in = 0.0f, stroke_out = 0.0f;
    if (stroke->enabled) {
        if (stroke->variant == PX_STYLE_STROKE_INSIDE) stroke_in = stroke->size;
        else if (stroke->variant == PX_STYLE_STROKE_CENTER) stroke_in = stroke_out = stroke->size * 0.5f;
        else stroke_out = stroke->size;
    }
    const float *din = stroke_in > 0.0f ? dist_in(c) : NULL;
    const float *dout = stroke_out > 0.0f ? dist_out(c) : NULL;
    const bool bevel_inside = bevel->enabled && bevel->variant != PX_BEVEL_OUTER;
    if (bevel_inside) bevel_shading(c);
    float rgb[PX_STYLE_COUNT][3], rgb2[3];
    for (int k = 0; k < PX_STYLE_COUNT; ++k) unit_color(fx[k].color, rgb[k]);
    unit_color(bevel->color2, rgb2);

    PxRect r = px_rect_intersect(c->work, c->area);
#pragma omp parallel for schedule(static)
    for (int y = r.y; y < r.y + r.h; ++y) {
        for (int x = r.x; x < r.x + r.w; ++x) {
            const int wx = x - c->work.x, wy = y - c->work.y;
            const size_t i = (size_t)wy * c->work.w + wx;
            const float a = c->alpha[i];
            float ring = 0.0f;
            if (dout) ring = px_maxf(0.0f, px_clamp01(stroke_out + 0.5f - dout[i]) - a);
            if (a <= 0.0f && ring <= 0.0f) continue;
            float acc[4] = {0, 0, 0, 0};
            if (a > 0.0f) {
                int lx = x - l->x, ly = y - l->y;
                if (lx >= 0 && ly >= 0 && lx < l->pixels->width && ly < l->pixels->height) {
                    const uint8_t *p = px_raster_at(l->pixels, lx, ly);
                    acc[0] = px_unit(p[0]);
                    acc[1] = px_unit(p[1]);
                    acc[2] = px_unit(p[2]);
                }
                acc[3] = s->fill_opacity;
                /* pilha de baixo para cima, alfa relativo à forma */
                if (fx[PX_STYLE_GRADIENT_OVERLAY].enabled) {
                    float g[3];
                    gradient_color(c, &fx[PX_STYLE_GRADIENT_OVERLAY], (float)x + 0.5f, (float)y + 0.5f, g);
                    stack(acc, g, fx[PX_STYLE_GRADIENT_OVERLAY].opacity, fx[PX_STYLE_GRADIENT_OVERLAY].blend);
                }
                if (fx[PX_STYLE_COLOR_OVERLAY].enabled)
                    stack(acc, rgb[PX_STYLE_COLOR_OVERLAY], fx[PX_STYLE_COLOR_OVERLAY].opacity,
                          fx[PX_STYLE_COLOR_OVERLAY].blend);
                if (satin) {
                    float v = fabsf(sample(c, satin, (float)wx - satin_dx, (float)wy - satin_dy) -
                                    sample(c, satin, (float)wx + satin_dx, (float)wy + satin_dy));
                    v = px_clamp01(v);
                    stack(acc, rgb[PX_STYLE_SATIN], (sat->invert ? 1.0f - v : v) * sat->opacity, sat->blend);
                }
                if (inner_glow) {
                    float v = inner_glow[i];
                    stack(acc, rgb[PX_STYLE_INNER_GLOW], (ing->variant == PX_GLOW_CENTER ? 1.0f - v : v) * ing->opacity,
                          ing->blend);
                }
                if (inner_shadow)
                    stack(acc, rgb[PX_STYLE_INNER_SHADOW],
                          sample(c, inner_shadow, (float)wx - ishadow_dx, (float)wy - ishadow_dy) * ins->opacity,
                          ins->blend);
                if (din) stack(acc, rgb[PX_STYLE_STROKE], px_clamp01(stroke_in + 0.5f - din[i]) * stroke->opacity, stroke->blend);
                if (bevel_inside) {
                    stack(acc, rgb2, c->sh[i] * bevel->opacity2, bevel->blend2);
                    stack(acc, rgb[PX_STYLE_BEVEL], c->hi[i] * bevel->opacity, bevel->blend);
                }
            }
            /* corpo (alfa relativo × forma) e anel de fora do traçado: coberturas que se completam */
            float body_alpha = acc[3] * a, ring_alpha = ring * stroke->opacity, total = body_alpha + ring_alpha;
            if (total <= 0.0f) continue;
            uint8_t *o = px_raster_at(body, x - c->area.x, y - c->area.y);
            for (int k = 0; k < 3; ++k) o[k] = px_byte((acc[k] * body_alpha + rgb[PX_STYLE_STROKE][k] * ring_alpha) / total);
            o[3] = px_byte(total);
        }
    }
    free(inner_shadow);
    free(inner_glow);
    free(satin);
    return body;
}

/* Mesclar se: rampa de 0 a 1 em [de, até] no preto e de 1 a 0 no branco. */
static float blend_if_factor(const uint8_t range[4], float v) {
    if (v < range[0]) return 0.0f;
    if (v < range[1]) return (v - range[0]) / (float)(range[1] - range[0]);
    if (v <= range[2]) return 1.0f;
    if (v < range[3]) return (range[3] - v) / (float)(range[3] - range[2]);
    return 0.0f;
}

static void apply_blend_if(const Ctx *c, PxRaster *body, const PxRaster *below) {
    if (blend_if_neutral(c->s)) return;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < body->height; ++y)
        for (int x = 0; x < body->width; ++x) {
            uint8_t *p = px_raster_at(body, x, y);
            if (!p[3]) continue;
            const uint8_t *b = px_raster_at(below, x, y);
            float self = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
            float under = 0.299f * b[0] + 0.587f * b[1] + 0.114f * b[2];
            float k = blend_if_factor(c->s->blend_if[0], self) * blend_if_factor(c->s->blend_if[1], under);
            p[3] = px_byte(px_unit(p[3]) * k);
        }
}

/* Camada temporária com o corpo, para entrar com o modo, a opacidade e o Dissolver da camada. */
static PxLayer body_layer(const PxLayer *l, PxRaster *body, PxRect area) {
    PxLayer t = *l;
    t.kind = PX_LAYER_RASTER;
    t.pixels = body;
    t.x = area.x;
    t.y = area.y;
    t.mask = NULL;
    t.style = NULL;
    t.source = NULL;
    return t;
}

void px_style_composite(const PxLayer *l, PxRect bounds, PxRaster *acc, PxRect area, bool atop) {
    Ctx c;
    if (!prepare(&c, l, bounds, area)) {
        release(&c);
        return;
    }
    PxRaster *body = draw_body(&c);
    apply_blend_if(&c, body, acc); /* "camada de baixo" = o que já estava antes dos efeitos de fora */
    draw_outer(&c, acc, atop, l->opacity);
    PxLayer t = body_layer(l, body, area);
    if (atop) px_composite_layer_atop(acc, area.x, area.y, &t);
    else px_composite_layer_onto(acc, area.x, area.y, &t);
    px_raster_release(body);
    release(&c);
}

PxRaster *px_style_split(const PxLayer *l, PxRect bounds, PxRaster *acc, PxRect area) {
    Ctx c;
    if (!prepare(&c, l, bounds, area)) {
        release(&c);
        return px_raster_new(area.w, area.h);
    }
    PxRaster *body = draw_body(&c);
    apply_blend_if(&c, body, acc);
    draw_outer(&c, acc, false, l->opacity);
    release(&c);
    return body;
}
