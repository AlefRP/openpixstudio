/* px_smart.c — objeto inteligente (ver px_smart.h). */
#include "px_smart.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool finite_quad(const double q[8]) {
    for (int i = 0; i < 8; ++i)
        if (!isfinite(q[i]) || fabs(q[i]) > 1e7) return false;
    return true;
}

PxSmart *px_smart_new(PxRaster *original, const double quad[8]) {
    if (!original || !quad || !finite_quad(quad)) return NULL;
    PxSmart *s = px_malloc(sizeof *s);
    s->refs = 1;
    s->original = px_raster_retain(original);
    memcpy(s->quad, quad, sizeof s->quad);
    return s;
}

PxSmart *px_smart_retain(PxSmart *s) {
    if (s) s->refs++;
    return s;
}

void px_smart_release(PxSmart *s) {
    if (!s || --s->refs > 0) return;
    px_raster_release(s->original);
    free(s);
}

PxSmart *px_smart_with_quad(const PxSmart *s, const double quad[8]) {
    return s ? px_smart_new(s->original, quad) : NULL;
}

PxSmart *px_smart_transformed(const PxSmart *s, const double m[6]) {
    if (!s || !m) return NULL;
    double q[8];
    for (int i = 0; i < 4; ++i) {
        const double x = s->quad[i * 2], y = s->quad[i * 2 + 1];
        q[i * 2] = m[0] * x + m[2] * y + m[4];
        q[i * 2 + 1] = m[1] * x + m[3] * y + m[5];
    }
    return px_smart_new(s->original, q);
}

PxSmart *px_smart_replaced(const PxSmart *s, PxRaster *original) {
    return s ? px_smart_new(original, s->quad) : NULL;
}

void px_smart_rect_quad(double x, double y, double w, double h, double quad[8]) {
    const double q[8] = {x, y, x + w, y, x + w, y + h, x, y + h};
    memcpy(quad, q, sizeof q);
}

PxTransformResult px_smart_render(const PxSmart *s, PxTransformQuality quality, PxRaster **out, PxRect *bounds) {
    *out = NULL;
    if (!s) return PX_TRANSFORM_INVALID;
    PxQuad q;
    for (int i = 0; i < 4; ++i) {
        q.x[i] = s->quad[i * 2];
        q.y[i] = s->quad[i * 2 + 1];
    }
    return px_raster_warp(s->original, &q, quality, out, bounds);
}
