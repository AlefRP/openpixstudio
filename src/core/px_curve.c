#include "px_curve.h"

#include <math.h>

/* Distância mínima entre dois pontos no eixo x: evita divisão por quase zero. */
#define CURVE_MIN_GAP (1.0f / 1024.0f)

void px_curve_reset(PxCurve *c) {
    c->count = 2;
    c->x[0] = 0.0f;
    c->y[0] = 0.0f;
    c->x[1] = 1.0f;
    c->y[1] = 1.0f;
}

void px_curve_set(PxCurve *c, const float *xy, int count) {
    PxCurve out;
    out.count = 0;
    for (int i = 0; i < count && out.count < PX_CURVE_MAX_POINTS; ++i) {
        float x = xy[i * 2], y = xy[i * 2 + 1];
        if (!isfinite(x) || !isfinite(y)) continue;
        x = px_clamp01(x);
        y = px_clamp01(y);
        /* inserção ordenada (são poucos pontos) */
        int pos = out.count;
        while (pos > 0 && out.x[pos - 1] > x) --pos;
        bool duplicate = (pos > 0 && x - out.x[pos - 1] < CURVE_MIN_GAP) ||
                         (pos < out.count && out.x[pos] - x < CURVE_MIN_GAP);
        if (duplicate) continue;
        for (int k = out.count; k > pos; --k) {
            out.x[k] = out.x[k - 1];
            out.y[k] = out.y[k - 1];
        }
        out.x[pos] = x;
        out.y[pos] = y;
        out.count++;
    }
    if (out.count < 2) px_curve_reset(&out);
    *c = out;
}

bool px_curve_is_identity(const PxCurve *c) {
    for (int i = 0; i < c->count; ++i)
        if (fabsf(c->x[i] - c->y[i]) > 1e-4f) return false;
    return true;
}

/* Inclinações nos pontos, ajustadas para a curva ser monótona em cada trecho. */
static void tangents(const PxCurve *c, float m[PX_CURVE_MAX_POINTS]) {
    const int n = c->count;
    float d[PX_CURVE_MAX_POINTS] = {0}; /* inclinação da reta de cada trecho */
    for (int i = 0; i < n - 1; ++i) d[i] = (c->y[i + 1] - c->y[i]) / (c->x[i + 1] - c->x[i]);
    m[0] = d[0];
    m[n - 1] = d[n - 2];
    for (int i = 1; i < n - 1; ++i) m[i] = d[i - 1] * d[i] <= 0.0f ? 0.0f : (d[i - 1] + d[i]) * 0.5f;
    for (int i = 0; i < n - 1; ++i) {
        if (d[i] == 0.0f) {
            m[i] = m[i + 1] = 0.0f;
            continue;
        }
        float a = m[i] / d[i], b = m[i + 1] / d[i];
        float s = a * a + b * b;
        if (s > 9.0f) { /* inclinações grandes demais fariam a curva passar do ponto */
            float t = 3.0f / sqrtf(s);
            m[i] = t * a * d[i];
            m[i + 1] = t * b * d[i];
        }
    }
}

static float eval_with(const PxCurve *c, const float *m, float x) {
    const int n = c->count;
    if (x <= c->x[0]) return c->y[0];
    if (x >= c->x[n - 1]) return c->y[n - 1];
    int i = 0;
    while (i < n - 2 && x > c->x[i + 1]) ++i;
    float h = c->x[i + 1] - c->x[i];
    float t = (x - c->x[i]) / h;
    float t2 = t * t, t3 = t2 * t;
    /* polinômios de Hermite */
    float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t;
    float h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
    return px_clamp01(h00 * c->y[i] + h10 * h * m[i] + h01 * c->y[i + 1] + h11 * h * m[i + 1]);
}

float px_curve_eval(const PxCurve *c, float x) {
    if (c->count < 2) return px_clamp01(x);
    float m[PX_CURVE_MAX_POINTS];
    tangents(c, m);
    return eval_with(c, m, x);
}

void px_curve_lut(const PxCurve *c, uint8_t lut[256]) {
    if (c->count < 2) {
        for (int v = 0; v < 256; ++v) lut[v] = (uint8_t)v;
        return;
    }
    float m[PX_CURVE_MAX_POINTS];
    tangents(c, m);
    for (int v = 0; v < 256; ++v) lut[v] = px_byte(eval_with(c, m, (float)v / 255.0f));
}
