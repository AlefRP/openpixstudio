#include "px_raster.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Criação e contagem de referências
 * ------------------------------------------------------------------------- */

static PxRaster *raster_alloc(int width, int height, bool zero) {
    PxRaster *r = px_malloc(sizeof *r);
    r->width = width > 0 ? width : 1;
    r->height = height > 0 ? height : 1;
    r->refcount = 1;
    size_t bytes = (size_t)r->width * (size_t)r->height * 4u;
    r->data = zero ? px_calloc(bytes, 1) : px_malloc(bytes);
    return r;
}

PxRaster *px_raster_new(int width, int height) { return raster_alloc(width, height, true); }

PxRaster *px_raster_new_filled(int width, int height, PxColor8 c) {
    PxRaster *r = raster_alloc(width, height, false);
    size_t n = (size_t)r->width * (size_t)r->height;
    for (size_t i = 0; i < n; ++i) {
        uint8_t *p = r->data + i * 4u;
        p[0] = c.r;
        p[1] = c.g;
        p[2] = c.b;
        p[3] = c.a;
    }
    return r;
}

PxRaster *px_raster_from_rgba(int width, int height, const uint8_t *rgba) {
    PxRaster *r = raster_alloc(width, height, false);
    memcpy(r->data, rgba, px_raster_bytes(r));
    return r;
}

PxRaster *px_raster_clone(const PxRaster *src) {
    return px_raster_from_rgba(src->width, src->height, src->data);
}

PxRaster *px_raster_retain(PxRaster *r) {
    if (r) r->refcount++;
    return r;
}

void px_raster_release(PxRaster *r) {
    if (!r) return;
    if (--r->refcount == 0) {
        free(r->data);
        free(r);
    }
}

void px_raster_make_unique(PxRaster **r) {
    if ((*r)->refcount > 1) {
        PxRaster *copy = px_raster_clone(*r);
        px_raster_release(*r);
        *r = copy;
    }
}

bool px_raster_content_bounds(const PxRaster *r, PxRect *out) {
    int x0 = r->width, y0 = r->height, x1 = -1, y1 = -1;
    for (int y = 0; y < r->height; ++y) {
        const uint8_t *row = px_raster_at(r, 0, y);
        int first = -1, last = -1;
        for (int x = 0; x < r->width; ++x) {
            if (!row[(size_t)x * 4u + 3u]) continue;
            if (first < 0) first = x;
            last = x;
        }
        if (first < 0) continue;
        x0 = px_mini(x0, first);
        x1 = px_maxi(x1, last);
        y0 = px_mini(y0, y);
        y1 = y;
    }
    if (x1 < 0) return false;
    *out = px_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    return true;
}

/* ---------------------------------------------------------------------------
 * Geometria genérica (bpp bytes por pixel)
 * ------------------------------------------------------------------------- */

void px_pixels_crop(const uint8_t *src, int sw, int sh, int bpp, PxRect area, uint8_t *dst) {
    memset(dst, 0, (size_t)area.w * (size_t)area.h * (size_t)bpp);
    PxRect inside = px_rect_intersect(area, px_rect(0, 0, sw, sh));
    if (px_rect_is_empty(inside)) return;
    size_t row_bytes = (size_t)inside.w * (size_t)bpp;
    for (int y = inside.y; y < inside.y + inside.h; ++y) {
        const uint8_t *s = src + ((size_t)y * (size_t)sw + (size_t)inside.x) * (size_t)bpp;
        uint8_t *d = dst + ((size_t)(y - area.y) * (size_t)area.w + (size_t)(inside.x - area.x)) * (size_t)bpp;
        memcpy(d, s, row_bytes);
    }
}

void px_pixels_flip(const uint8_t *src, int w, int h, int bpp, bool horizontal, uint8_t *dst) {
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sx = horizontal ? w - 1 - x : x;
            int sy = horizontal ? y : h - 1 - y;
            memcpy(dst + ((size_t)y * w + x) * bpp, src + ((size_t)sy * w + sx) * bpp, (size_t)bpp);
        }
    }
}

void px_pixels_rotate(const uint8_t *src, int w, int h, int bpp, int quarter_turns_cw, uint8_t *dst) {
    int q = ((quarter_turns_cw % 4) + 4) % 4;
    int dw = (q % 2) ? h : w;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int dx, dy;
            switch (q) {
            case 1: dx = h - 1 - y; dy = x; break;         /* 90° horário */
            case 2: dx = w - 1 - x; dy = h - 1 - y; break; /* 180° */
            case 3: dx = y; dy = w - 1 - x; break;         /* 270° horário = 90° anti-horário */
            default: dx = x; dy = y; break;
            }
            memcpy(dst + ((size_t)dy * dw + dx) * bpp, src + ((size_t)y * w + x) * bpp, (size_t)bpp);
        }
    }
}

PxRaster *px_raster_crop(const PxRaster *src, PxRect area) {
    PxRaster *r = raster_alloc(area.w, area.h, false);
    px_pixels_crop(src->data, src->width, src->height, 4, area, r->data);
    return r;
}

PxRaster *px_raster_flipped(const PxRaster *src, bool horizontal) {
    PxRaster *r = raster_alloc(src->width, src->height, false);
    px_pixels_flip(src->data, src->width, src->height, 4, horizontal, r->data);
    return r;
}

PxRaster *px_raster_rotated(const PxRaster *src, int quarter_turns_cw) {
    bool swap = (((quarter_turns_cw % 4) + 4) % 4) % 2 == 1;
    PxRaster *r = raster_alloc(swap ? src->height : src->width, swap ? src->width : src->height, false);
    px_pixels_rotate(src->data, src->width, src->height, 4, quarter_turns_cw, r->data);
    return r;
}

/* ---------------------------------------------------------------------------
 * Reamostragem separável em alfa pré-multiplicado
 *
 * Para cada pixel de saída calculamos, uma única vez, a lista de pixels de
 * entrada que contribuem e seus pesos ("contribuições"). Na redução o núcleo é
 * esticado pela razão de escala, o que equivale a uma média de área.
 * ------------------------------------------------------------------------- */

typedef struct Contrib {
    int first;      /* primeiro índice de entrada */
    int count;      /* quantos índices */
    float *weights; /* count pesos normalizados */
} Contrib;

static float filter_support(PxResample f) { return f == PX_RESAMPLE_BICUBIC ? 2.0f : 1.0f; }

static float filter_kernel(PxResample f, float x) {
    x = fabsf(x);
    if (f == PX_RESAMPLE_BICUBIC) {
        const float a = -0.5f; /* Keys */
        if (x < 1.0f) return (a + 2.0f) * x * x * x - (a + 3.0f) * x * x + 1.0f;
        if (x < 2.0f) return a * x * x * x - 5.0f * a * x * x + 8.0f * a * x - 4.0f * a;
        return 0.0f;
    }
    return x < 1.0f ? 1.0f - x : 0.0f; /* bilinear (triângulo) */
}

static Contrib *make_contribs(int in_size, int out_size, PxResample f) {
    Contrib *c = px_calloc((size_t)out_size, sizeof *c);
    float scale = (float)in_size / (float)out_size;
    float stretch = scale > 1.0f ? scale : 1.0f;
    float support = filter_support(f) * stretch;
    for (int i = 0; i < out_size; ++i) {
        float center = ((float)i + 0.5f) * scale - 0.5f;
        int first = (int)floorf(center - support);
        int last = (int)ceilf(center + support);
        c[i].first = first;
        c[i].count = last - first + 1;
        c[i].weights = px_malloc((size_t)c[i].count * sizeof(float));
        float sum = 0.0f;
        for (int k = 0; k < c[i].count; ++k) {
            float w = filter_kernel(f, ((float)(first + k) - center) / stretch);
            c[i].weights[k] = w;
            sum += w;
        }
        if (sum != 0.0f)
            for (int k = 0; k < c[i].count; ++k) c[i].weights[k] /= sum;
    }
    return c;
}

static void free_contribs(Contrib *c, int n) {
    for (int i = 0; i < n; ++i) free(c[i].weights);
    free(c);
}

static PxRaster *resample_nearest(const PxRaster *src, int w, int h) {
    PxRaster *r = raster_alloc(w, h, false);
    for (int y = 0; y < h; ++y) {
        int sy = px_clampi((int)(((float)y + 0.5f) * src->height / h), 0, src->height - 1);
        for (int x = 0; x < w; ++x) {
            int sx = px_clampi((int)(((float)x + 0.5f) * src->width / w), 0, src->width - 1);
            memcpy(px_raster_at(r, x, y), px_raster_at(src, sx, sy), 4);
        }
    }
    return r;
}

PxRaster *px_raster_resampled(const PxRaster *src, int width, int height, PxResample filter) {
    width = px_clampi(width, 1, PX_MAX_DIM);
    height = px_clampi(height, 1, PX_MAX_DIM);
    if (filter == PX_RESAMPLE_NEAREST) return resample_nearest(src, width, height);

    const int sw = src->width, sh = src->height;
    Contrib *cx = make_contribs(sw, width, filter);
    Contrib *cy = make_contribs(sh, height, filter);

    /* Passo 1: horizontal. tmp tem width x sh pixels, em float pré-multiplicado. */
    float *tmp = px_malloc((size_t)width * (size_t)sh * 4u * sizeof(float));
#pragma omp parallel for schedule(static)
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < width; ++x) {
            float acc[4] = {0, 0, 0, 0};
            const Contrib *c = &cx[x];
            for (int k = 0; k < c->count; ++k) {
                int sx = px_clampi(c->first + k, 0, sw - 1);
                const uint8_t *p = px_raster_at(src, sx, y);
                float a = px_unit(p[3]);
                float w = c->weights[k];
                acc[0] += px_unit(p[0]) * a * w;
                acc[1] += px_unit(p[1]) * a * w;
                acc[2] += px_unit(p[2]) * a * w;
                acc[3] += a * w;
            }
            memcpy(tmp + ((size_t)y * width + x) * 4u, acc, sizeof acc);
        }
    }

    /* Passo 2: vertical, e volta para alfa não pré-multiplicado. */
    PxRaster *r = raster_alloc(width, height, false);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < height; ++y) {
        const Contrib *c = &cy[y];
        for (int x = 0; x < width; ++x) {
            float acc[4] = {0, 0, 0, 0};
            for (int k = 0; k < c->count; ++k) {
                int sy = px_clampi(c->first + k, 0, sh - 1);
                const float *p = tmp + ((size_t)sy * width + x) * 4u;
                float w = c->weights[k];
                acc[0] += p[0] * w;
                acc[1] += p[1] * w;
                acc[2] += p[2] * w;
                acc[3] += p[3] * w;
            }
            uint8_t *d = px_raster_at(r, x, y);
            float a = px_clamp01(acc[3]);
            if (a > 0.0f) {
                d[0] = px_byte(acc[0] / a);
                d[1] = px_byte(acc[1] / a);
                d[2] = px_byte(acc[2] / a);
            } else {
                d[0] = d[1] = d[2] = 0;
            }
            d[3] = px_byte(a);
        }
    }

    free(tmp);
    free_contribs(cx, width);
    free_contribs(cy, height);
    return r;
}

