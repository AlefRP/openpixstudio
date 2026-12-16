#include "px_transform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static void rotation(double degrees, double *c, double *s) {
    double radians = remainder(degrees, 360.0) * (3.14159265358979323846 / 180.0);
    *c = cos(radians);
    *s = sin(radians);
    /* Quartos de volta exatos: sem isso, cos(90°) dá 6e-17 e a imagem cresceria um pixel. */
    if (fabs(*c) < 1e-12) *c = 0.0;
    if (fabs(*s) < 1e-12) *s = 0.0;
}

PxTransformResult px_transform_bounds(int width, int height, const PxTransform *t, PxRect *out) {
    if (!out) return PX_TRANSFORM_INVALID;
    *out = px_rect(0, 0, 0, 0);
    if (!t || width < 1 || height < 1 || width > PX_MAX_DIM || height > PX_MAX_DIM || !isfinite(t->scale_x) ||
        !isfinite(t->scale_y) || !isfinite(t->degrees_clockwise) || t->scale_x <= 0.0 || t->scale_y <= 0.0)
        return PX_TRANSFORM_INVALID;

    double c, s;
    rotation(t->degrees_clockwise, &c, &s);
    double w = width * t->scale_x, h = height * t->scale_y;
    double extent_w = fabs(c) * w + fabs(s) * h;
    double extent_h = fabs(s) * w + fabs(c) * h;
    if (!isfinite(extent_w) || !isfinite(extent_h) || extent_w > PX_MAX_DIM || extent_h > PX_MAX_DIM)
        return PX_TRANSFORM_TOO_LARGE;
    int ow = px_maxi(1, (int)ceil(extent_w - 1e-9));
    int oh = px_maxi(1, (int)ceil(extent_h - 1e-9));
    *out = px_rect((int)floor((width - ow) / 2.0), (int)floor((height - oh) / 2.0), ow, oh);
    return PX_TRANSFORM_OK;
}

/* A transformação já analisada: onde cada pixel do resultado vai buscar o seu valor. */
typedef struct Mapping {
    PxRect bounds;
    double c, s;
    double scale_x, scale_y;
    double src_cx, src_cy; /* centro da origem, em índices de pixel */
    bool identity;
    int quarter_turns; /* 1..3 quando é só um giro de 90°/180°/270°; 0 caso contrário */
} Mapping;

static PxTransformResult mapping_for(int width, int height, const PxTransform *t, Mapping *m) {
    PxTransformResult result = px_transform_bounds(width, height, t, &m->bounds);
    if (result != PX_TRANSFORM_OK) return result;
    rotation(t->degrees_clockwise, &m->c, &m->s);
    m->scale_x = t->scale_x;
    m->scale_y = t->scale_y;
    m->src_cx = width / 2.0 - 0.5;
    m->src_cy = height / 2.0 - 0.5;
    bool unscaled = t->scale_x == 1.0 && t->scale_y == 1.0;
    m->identity = unscaled && m->c == 1.0 && m->s == 0.0;
    m->quarter_turns = 0;
    if (unscaled && m->c == 0.0) m->quarter_turns = m->s > 0.0 ? 1 : 3;
    if (unscaled && m->c == -1.0 && m->s == 0.0) m->quarter_turns = 2;
    return PX_TRANSFORM_OK;
}

/* Ponto da origem que cai no centro do pixel (x, y) do resultado. */
static inline void source_point(const Mapping *m, int x, int y, double *sx, double *sy) {
    double dx = x + 0.5 - m->bounds.w / 2.0, dy = y + 0.5 - m->bounds.h / 2.0;
    /* desfaz a rotação e depois a escala */
    *sx = (m->c * dx + m->s * dy) / m->scale_x + m->src_cx;
    *sy = (-m->s * dx + m->c * dy) / m->scale_y + m->src_cy;
}

static void sample_bilinear(const PxRaster *src, double x, double y, uint8_t *out) {
    /* A conferência de limites vem antes do floor: também barra infinitos de escalas minúsculas. */
    if (!isfinite(x) || !isfinite(y) || x <= -1.0 || y <= -1.0 || x >= src->width || y >= src->height) return;
    int x0 = (int)floor(x), y0 = (int)floor(y);
    double fx = x - x0, fy = y - y0;
    double alpha = 0.0, rgb[3] = {0.0, 0.0, 0.0};
    for (int j = 0; j < 2; ++j) {
        int sy = y0 + j;
        if (sy < 0 || sy >= src->height) continue;
        for (int i = 0; i < 2; ++i) {
            int sx = x0 + i;
            if (sx < 0 || sx >= src->width) continue;
            const uint8_t *p = px_raster_at(src, sx, sy);
            double weight = (i ? fx : 1.0 - fx) * (j ? fy : 1.0 - fy) * p[3];
            alpha += weight;
            for (int channel = 0; channel < 3; ++channel) rgb[channel] += weight * p[channel];
        }
    }
    out[3] = (uint8_t)px_clampi((int)(alpha + 0.5), 0, 255);
    if (out[3]) {
        for (int channel = 0; channel < 3; ++channel)
            out[channel] = (uint8_t)px_clampi((int)(rgb[channel] / alpha + 0.5), 0, 255);
    }
}

static void sample_nearest(const PxRaster *src, double x, double y, uint8_t *out) {
    if (!isfinite(x) || !isfinite(y)) return;
    double rx = floor(x + 0.5), ry = floor(y + 0.5);
    if (rx < 0.0 || ry < 0.0 || rx >= src->width || ry >= src->height) return;
    memcpy(out, px_raster_at(src, (int)rx, (int)ry), 4);
}

PxTransformResult px_raster_transform(const PxRaster *src, const PxTransform *t, PxTransformQuality quality,
                                      PxRaster **out) {
    if (!out) return PX_TRANSFORM_INVALID;
    *out = NULL;
    if (!src || !src->data) return PX_TRANSFORM_INVALID;
    Mapping m;
    PxTransformResult result = mapping_for(src->width, src->height, t, &m);
    if (result != PX_TRANSFORM_OK) return result;
    if (m.identity) {
        *out = px_raster_retain((PxRaster *)src);
        return PX_TRANSFORM_OK;
    }

    /* Aqui a falta de memória é devolvida como erro, sem encerrar o programa:
     * transformar é pedir um raster possivelmente enorme, e o documento continua intacto. */
    PxRaster *dst = calloc(1, sizeof *dst);
    if (!dst) return PX_TRANSFORM_NO_MEMORY;
    dst->width = m.bounds.w;
    dst->height = m.bounds.h;
    dst->refcount = 1;
    dst->data = calloc((size_t)m.bounds.w * (size_t)m.bounds.h, 4);
    if (!dst->data) {
        free(dst);
        return PX_TRANSFORM_NO_MEMORY;
    }

    if (m.quarter_turns) { /* giro exato: só troca os pixels de lugar */
        px_pixels_rotate(src->data, src->width, src->height, 4, m.quarter_turns, dst->data);
        *out = dst;
        return PX_TRANSFORM_OK;
    }

#pragma omp parallel for schedule(static) if ((size_t)m.bounds.w * (size_t)m.bounds.h > 65536)
    for (int y = 0; y < m.bounds.h; ++y) {
        for (int x = 0; x < m.bounds.w; ++x) {
            double sx, sy;
            source_point(&m, x, y, &sx, &sy);
            if (quality == PX_TRANSFORM_FAST) sample_nearest(src, sx, sy, px_raster_at(dst, x, y));
            else sample_bilinear(src, sx, sy, px_raster_at(dst, x, y));
        }
    }
    *out = dst;
    return PX_TRANSFORM_OK;
}

/* Valor da máscara num ponto qualquer, com interpolação; fora dela vale `outside`. */
static uint8_t mask_sample(const PxMask *src, double x, double y, uint8_t outside) {
    /* longe da máscara nem vale converter para inteiro (o valor poderia não caber) */
    if (!isfinite(x) || !isfinite(y) || x <= -1.0 || y <= -1.0 || x >= src->width || y >= src->height)
        return outside;
    int x0 = (int)floor(x), y0 = (int)floor(y);
    double fx = x - x0, fy = y - y0, sum = 0.0;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            int sx = x0 + i, sy = y0 + j;
            bool inside = sx >= 0 && sy >= 0 && sx < src->width && sy < src->height;
            double value = inside ? src->data[(size_t)sy * src->width + sx] : outside;
            sum += (i ? fx : 1.0 - fx) * (j ? fy : 1.0 - fy) * value;
        }
    }
    return (uint8_t)px_clampi((int)(sum + 0.5), 0, 255);
}

PxTransformResult px_mask_transform(const PxMask *src, const PxTransform *t, uint8_t outside, PxMask **out) {
    if (!out) return PX_TRANSFORM_INVALID;
    *out = NULL;
    if (!src || !src->data) return PX_TRANSFORM_INVALID;
    Mapping m;
    PxTransformResult result = mapping_for(src->width, src->height, t, &m);
    if (result != PX_TRANSFORM_OK) return result;
    if (m.identity) {
        *out = px_mask_retain((PxMask *)src);
        return PX_TRANSFORM_OK;
    }
    if (m.quarter_turns) {
        *out = px_mask_rotated(src, m.quarter_turns);
        return PX_TRANSFORM_OK;
    }
    PxMask *dst = px_mask_new(m.bounds.w, m.bounds.h);
#pragma omp parallel for schedule(static) if ((size_t)m.bounds.w * (size_t)m.bounds.h > 65536)
    for (int y = 0; y < m.bounds.h; ++y) {
        for (int x = 0; x < m.bounds.w; ++x) {
            double sx, sy;
            source_point(&m, x, y, &sx, &sy);
            dst->data[(size_t)y * dst->width + x] = mask_sample(src, sx, sy, outside);
        }
    }
    *out = dst;
    return PX_TRANSFORM_OK;
}

/* ---------------------------------------------------------------------------
 * Transformação projetiva (quatro cantos)
 * ------------------------------------------------------------------------- */

/* Homografia que leva o quadrado unitário (u, v) ao quadrilátero: (X, Y) = (m0 u + m1 v + m2, m3 u + m4 v + m5) / (m6 u + m7 v + 1). */
static bool square_to_quad(const PxQuad *q, double m[9]) {
    const double *x = q->x, *y = q->y;
    double sx = x[0] - x[1] + x[2] - x[3], sy = y[0] - y[1] + y[2] - y[3];
    double g = 0.0, h = 0.0;
    if (fabs(sx) > 1e-12 || fabs(sy) > 1e-12) {
        double dx1 = x[1] - x[2], dx2 = x[3] - x[2], dy1 = y[1] - y[2], dy2 = y[3] - y[2];
        double det = dx1 * dy2 - dx2 * dy1;
        if (fabs(det) < 1e-12) return false;
        g = (sx * dy2 - dx2 * sy) / det;
        h = (dx1 * sy - sx * dy1) / det;
    }
    m[0] = x[1] - x[0] + g * x[1];
    m[1] = x[3] - x[0] + h * x[3];
    m[2] = x[0];
    m[3] = y[1] - y[0] + g * y[1];
    m[4] = y[3] - y[0] + h * y[3];
    m[5] = y[0];
    m[6] = g;
    m[7] = h;
    m[8] = 1.0;
    return true;
}

bool px_quad_homography(const PxQuad *quad, double m[9]) { return quad && m && square_to_quad(quad, m); }

static bool invert3(const double m[9], double out[9]) {
    double a = m[4] * m[8] - m[5] * m[7], b = m[5] * m[6] - m[3] * m[8], c = m[3] * m[7] - m[4] * m[6];
    double det = m[0] * a + m[1] * b + m[2] * c;
    if (!isfinite(det) || fabs(det) < 1e-18) return false;
    out[0] = a / det;
    out[1] = (m[2] * m[7] - m[1] * m[8]) / det;
    out[2] = (m[1] * m[5] - m[2] * m[4]) / det;
    out[3] = b / det;
    out[4] = (m[0] * m[8] - m[2] * m[6]) / det;
    out[5] = (m[2] * m[3] - m[0] * m[5]) / det;
    out[6] = c / det;
    out[7] = (m[1] * m[6] - m[0] * m[7]) / det;
    out[8] = (m[0] * m[4] - m[1] * m[3]) / det;
    return true;
}

/* Convexo, com lados não nulos e no mesmo sentido de giro (sem se cruzar). */
static bool quad_convex(const PxQuad *q) {
    int sign = 0;
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) & 3, k = (i + 2) & 3;
        if (!isfinite(q->x[i]) || !isfinite(q->y[i])) return false;
        double ex = q->x[j] - q->x[i], ey = q->y[j] - q->y[i];
        if (ex * ex + ey * ey < 1e-6) return false;
        double cross = ex * (q->y[k] - q->y[j]) - ey * (q->x[k] - q->x[j]);
        if (fabs(cross) < 1e-9) return false;
        int s = cross > 0.0 ? 1 : -1;
        if (sign && s != sign) return false;
        sign = s;
    }
    return true;
}

PxTransformResult px_quad_bounds(const PxQuad *q, PxRect *bounds) {
    if (!bounds) return PX_TRANSFORM_INVALID;
    *bounds = px_rect(0, 0, 0, 0);
    if (!q || !quad_convex(q)) return PX_TRANSFORM_INVALID;
    double x0 = q->x[0], x1 = q->x[0], y0 = q->y[0], y1 = q->y[0];
    for (int i = 1; i < 4; ++i) {
        x0 = fmin(x0, q->x[i]);
        x1 = fmax(x1, q->x[i]);
        y0 = fmin(y0, q->y[i]);
        y1 = fmax(y1, q->y[i]);
    }
    if (fabs(x0) > 1e9 || fabs(x1) > 1e9 || fabs(y0) > 1e9 || fabs(y1) > 1e9) return PX_TRANSFORM_TOO_LARGE;
    double left = floor(x0 + 1e-9), top = floor(y0 + 1e-9), right = ceil(x1 - 1e-9), bottom = ceil(y1 - 1e-9);
    if (right - left > PX_MAX_DIM || bottom - top > PX_MAX_DIM) return PX_TRANSFORM_TOO_LARGE;
    *bounds = px_rect((int)left, (int)top, px_maxi(1, (int)(right - left)), px_maxi(1, (int)(bottom - top)));
    return PX_TRANSFORM_OK;
}

/* Mapeamento inverso pronto: de um ponto do destino para o pixel da origem. */
typedef struct Warp {
    PxRect bounds;
    double inv[9];
    int width, height; /* da origem */
} Warp;

static PxTransformResult warp_for(int width, int height, const PxQuad *q, Warp *w) {
    PxTransformResult result = px_quad_bounds(q, &w->bounds);
    if (result != PX_TRANSFORM_OK) return result;
    double m[9];
    if (!square_to_quad(q, m) || !invert3(m, w->inv)) return PX_TRANSFORM_INVALID;
    /* o denominador precisa ser positivo dentro do quadrilátero: mede no centro e acerta o sinal */
    double cx = (q->x[0] + q->x[1] + q->x[2] + q->x[3]) / 4.0, cy = (q->y[0] + q->y[1] + q->y[2] + q->y[3]) / 4.0;
    if (w->inv[6] * cx + w->inv[7] * cy + w->inv[8] < 0.0)
        for (int i = 0; i < 9; ++i) w->inv[i] = -w->inv[i];
    w->width = width;
    w->height = height;
    return PX_TRANSFORM_OK;
}

/* Pixel da origem (centros em inteiros) que cai no centro do pixel (x, y) do resultado; false fora do plano. */
static inline bool warp_point(const Warp *w, int x, int y, double *sx, double *sy) {
    double X = w->bounds.x + x + 0.5, Y = w->bounds.y + y + 0.5;
    double den = w->inv[6] * X + w->inv[7] * Y + w->inv[8];
    if (den <= 1e-12) return false; /* além da linha do horizonte: não pertence à imagem */
    double u = (w->inv[0] * X + w->inv[1] * Y + w->inv[2]) / den;
    double v = (w->inv[3] * X + w->inv[4] * Y + w->inv[5]) / den;
    *sx = u * w->width - 0.5;
    *sy = v * w->height - 0.5;
    return true;
}

PxTransformResult px_raster_warp(const PxRaster *src, const PxQuad *q, PxTransformQuality quality, PxRaster **out,
                                 PxRect *bounds) {
    if (!out) return PX_TRANSFORM_INVALID;
    *out = NULL;
    if (!src || !src->data || !bounds) return PX_TRANSFORM_INVALID;
    Warp w;
    PxTransformResult result = warp_for(src->width, src->height, q, &w);
    if (result != PX_TRANSFORM_OK) return result;
    PxRaster *dst = calloc(1, sizeof *dst);
    if (!dst) return PX_TRANSFORM_NO_MEMORY;
    dst->width = w.bounds.w;
    dst->height = w.bounds.h;
    dst->refcount = 1;
    dst->data = calloc((size_t)w.bounds.w * (size_t)w.bounds.h, 4);
    if (!dst->data) {
        free(dst);
        return PX_TRANSFORM_NO_MEMORY;
    }
#pragma omp parallel for schedule(static) if ((size_t)w.bounds.w * (size_t)w.bounds.h > 65536)
    for (int y = 0; y < w.bounds.h; ++y) {
        for (int x = 0; x < w.bounds.w; ++x) {
            double sx, sy;
            if (!warp_point(&w, x, y, &sx, &sy)) continue;
            if (quality == PX_TRANSFORM_FAST) sample_nearest(src, sx, sy, px_raster_at(dst, x, y));
            else sample_bilinear(src, sx, sy, px_raster_at(dst, x, y));
        }
    }
    *bounds = w.bounds;
    *out = dst;
    return PX_TRANSFORM_OK;
}

PxTransformResult px_mask_warp(const PxMask *src, const PxQuad *q, uint8_t outside, PxMask **out, PxRect *bounds) {
    if (!out) return PX_TRANSFORM_INVALID;
    *out = NULL;
    if (!src || !src->data || !bounds) return PX_TRANSFORM_INVALID;
    Warp w;
    PxTransformResult result = warp_for(src->width, src->height, q, &w);
    if (result != PX_TRANSFORM_OK) return result;
    PxMask *dst = px_mask_new_filled(w.bounds.w, w.bounds.h, outside);
#pragma omp parallel for schedule(static) if ((size_t)w.bounds.w * (size_t)w.bounds.h > 65536)
    for (int y = 0; y < w.bounds.h; ++y) {
        for (int x = 0; x < w.bounds.w; ++x) {
            double sx, sy;
            if (warp_point(&w, x, y, &sx, &sy))
                dst->data[(size_t)y * dst->width + x] = mask_sample(src, sx, sy, outside);
        }
    }
    *bounds = w.bounds;
    *out = dst;
    return PX_TRANSFORM_OK;
}
