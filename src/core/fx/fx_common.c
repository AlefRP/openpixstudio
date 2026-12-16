/* fx_common.c — utilidades compartilhadas pelos efeitos. */
#include "fx_common.h"

#include "core/px_blur.h"

#include <math.h>
#include <string.h>

void fx_lut_identity(uint8_t lut[256]) {
    for (int v = 0; v < 256; ++v) lut[v] = (uint8_t)v;
}

void fx_copy(const PxRaster *src, PxRaster *dst) { memcpy(dst->data, src->data, px_raster_bytes(src)); }

void fx_apply_lut3(const PxRaster *src, PxRaster *dst, const uint8_t r[256], const uint8_t g[256],
                   const uint8_t b[256]) {
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        d[0] = r[s[0]];
        d[1] = g[s[1]];
        d[2] = b[s[2]];
        d[3] = s[3];
    }
}

void fx_apply_lut(const PxRaster *src, PxRaster *dst, const uint8_t lut[256]) { fx_apply_lut3(src, dst, lut, lut, lut); }

/* ---------------------------------------------------------------------------
 * RGB ↔ HSL
 * ------------------------------------------------------------------------- */

void fx_rgb_to_hsl(float r, float g, float b, float *h, float *s, float *l) {
    float mx = px_maxf(r, px_maxf(g, b)), mn = px_minf(r, px_minf(g, b));
    *l = (mx + mn) * 0.5f;
    if (mx - mn < 1e-6f) {
        *h = *s = 0.0f;
        return;
    }
    float d = mx - mn;
    *s = *l > 0.5f ? d / (2.0f - mx - mn) : d / (mx + mn);
    if (mx == r) *h = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (mx == g) *h = (b - r) / d + 2.0f;
    else *h = (r - g) / d + 4.0f;
    *h /= 6.0f;
}

static float hue_to_rgb(float p, float q, float t) {
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

void fx_hsl_to_rgb(float h, float s, float l, float *r, float *g, float *b) {
    if (s <= 0.0f) {
        *r = *g = *b = l;
        return;
    }
    float q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
    float p = 2.0f * l - q;
    *r = hue_to_rgb(p, q, h + 1.0f / 3.0f);
    *g = hue_to_rgb(p, q, h);
    *b = hue_to_rgb(p, q, h - 1.0f / 3.0f);
}

/* ---------------------------------------------------------------------------
 * Float pré-multiplicado
 * ------------------------------------------------------------------------- */

float *fx_to_premultiplied(const PxRaster *src) {
    size_t n = (size_t)src->width * (size_t)src->height;
    float *buf = px_malloc(n * 4u * sizeof(float));
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *p = src->data + i * 4;
        float a = px_unit(p[3]);
        float *o = buf + i * 4;
        o[0] = px_unit(p[0]) * a;
        o[1] = px_unit(p[1]) * a;
        o[2] = px_unit(p[2]) * a;
        o[3] = a;
    }
    return buf;
}

void fx_from_premultiplied(const float *buf, PxRaster *dst) {
    size_t n = (size_t)dst->width * (size_t)dst->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const float *p = buf + i * 4;
        uint8_t *o = dst->data + i * 4;
        float a = px_clamp01(p[3]);
        if (a > 1e-6f) {
            o[0] = px_byte(p[0] / a);
            o[1] = px_byte(p[1] / a);
            o[2] = px_byte(p[2] / a);
        } else {
            o[0] = o[1] = o[2] = 0;
        }
        o[3] = px_byte(a);
    }
}

/* Resto sempre positivo: -1 mod 5 = 4. */
static inline int wrap(int v, int n) {
    int r = v % n;
    return r < 0 ? r + n : r;
}

void fx_sample(const float *buf, int w, int h, float x, float y, FxEdge edge, float out[4]) {
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (!isfinite(x) || !isfinite(y)) return;
    /* as coordenadas se referem ao centro do pixel: (0.5, 0.5) é o primeiro */
    float fx = x - 0.5f, fy = y - 0.5f;
    if (fx < -1.0e6f || fy < -1.0e6f || fx > 1.0e6f || fy > 1.0e6f) return;
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float tx = fx - (float)x0, ty = fy - (float)y0;
    for (int j = 0; j < 2; ++j) {
        int sy = y0 + j;
        float wy = j ? ty : 1.0f - ty;
        for (int i = 0; i < 2; ++i) {
            int sx = x0 + i;
            float wgt = (i ? tx : 1.0f - tx) * wy;
            if (wgt <= 0.0f) continue;
            int cx = sx, cy = sy;
            if (edge == FX_EDGE_CLAMP) {
                cx = px_clampi(sx, 0, w - 1);
                cy = px_clampi(sy, 0, h - 1);
            } else if (edge == FX_EDGE_WRAP) {
                cx = wrap(sx, w);
                cy = wrap(sy, h);
            } else if (sx < 0 || sy < 0 || sx >= w || sy >= h) {
                continue;
            }
            const float *p = buf + ((size_t)cy * (size_t)w + (size_t)cx) * 4u;
            out[0] += p[0] * wgt;
            out[1] += p[1] * wgt;
            out[2] += p[2] * wgt;
            out[3] += p[3] * wgt;
        }
    }
}

uint64_t fx_luma_histogram(const PxRaster *src, uint64_t hist[256]) {
    memset(hist, 0, 256 * sizeof(uint64_t));
    size_t n = (size_t)src->width * (size_t)src->height;
    uint64_t total = 0;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *s = src->data + i * 4;
        if (s[3] == 0) continue;
        hist[px_byte(fx_luma(s))]++;
        total++;
    }
    return total;
}

/* ---------------------------------------------------------------------------
 * Utilidades da leva 4
 * ------------------------------------------------------------------------- */

float *fx_luma_plane(const PxRaster *src) {
    size_t n = (size_t)src->width * (size_t)src->height;
    float *plane = px_malloc(n * sizeof(float));
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) plane[i] = fx_luma(src->data + i * 4);
    return plane;
}

void fx_blur_plane(float *plane, int w, int h, float sigma) {
    if (sigma >= 0.1f) px_blur_gaussian(plane, w, h, 1, sigma);
}

void fx_hsl_shift(float rgb[3], float hue_turns, float saturation, float lightness) {
    float h, s, l;
    fx_rgb_to_hsl(rgb[0], rgb[1], rgb[2], &h, &s, &l);
    h += hue_turns;
    if (h < 0.0f) h += 1.0f;
    if (h >= 1.0f) h -= 1.0f;
    s = saturation <= 0.0f ? s * (1.0f + saturation) : s + (1.0f - s) * saturation;
    fx_hsl_to_rgb(h, px_clamp01(s), l, &rgb[0], &rgb[1], &rgb[2]);
    for (int c = 0; c < 3; ++c)
        rgb[c] = lightness >= 0.0f ? rgb[c] + (1.0f - rgb[c]) * lightness : rgb[c] * (1.0f + lightness);
}

float fx_value_noise(float x, float y, uint32_t seed) {
    float fx = floorf(x), fy = floorf(y);
    int ix = (int)fx, iy = (int)fy;
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx); /* suaviza a emenda entre as células */
    ty = ty * ty * (3.0f - 2.0f * ty);
    float a = px_noise01(ix, iy, seed), b = px_noise01(ix + 1, iy, seed);
    float c = px_noise01(ix, iy + 1, seed), d = px_noise01(ix + 1, iy + 1, seed);
    float top = a + (b - a) * tx, bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

void fx_cell_seed(int i, int j, float cell, uint32_t seed, float *x, float *y) {
    *x = ((float)i + 0.1f + 0.8f * px_noise01(i, j, seed)) * cell;
    *y = ((float)j + 0.1f + 0.8f * px_noise01(i, j, seed ^ 0x51ed270bu)) * cell;
}
