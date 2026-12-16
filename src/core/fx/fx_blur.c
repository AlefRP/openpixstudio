/*
 * fx_blur.c — desfoques. Trabalham em RGBA float com alfa PRÉ-multiplicado
 * (ver fx_common.h) para que pixels transparentes não contaminem os vizinhos.
 * O desfoque em si está em core/px_blur.c, compartilhado com as máscaras.
 */
#include "fx_common.h"

#include "core/px_blur.h"

#include <math.h>
#include <stdlib.h>

void px_gaussian_blur(const PxRaster *src, PxRaster *dst, float sigma) {
    float *buf = fx_to_premultiplied(src);
    px_blur_gaussian(buf, src->width, src->height, 4, sigma);
    fx_from_premultiplied(buf, dst);
    free(buf);
}

enum { BLUR_RADIUS };

static void gaussian_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    px_gaussian_blur(src, dst, e->v[BLUR_RADIUS]);
}

const PxEffectInfo px_fx_gaussian_blur = {
    .id = "gaussian_blur",
    .name = "Desfoque gaussiano",
    .group = PX_FXG_BLUR,
    .run = gaussian_blur,
    .param_count = 1,
    .params = {{"radius", "Raio", PX_PARAM_FLOAT, 0.1f, 250, 2, 0.1f, "px", NULL}},
};

static void box_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float *buf = fx_to_premultiplied(src);
    px_blur_box(buf, src->width, src->height, 4, (int)lroundf(e->v[BLUR_RADIUS]));
    fx_from_premultiplied(buf, dst);
    free(buf);
}

const PxEffectInfo px_fx_box_blur = {
    .id = "box_blur",
    .name = "Desfoque de caixa",
    .group = PX_FXG_BLUR,
    .run = box_blur,
    .param_count = 1,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 500, 3, 1, "px", NULL}},
};

/* ---------------------------------------------------------------------------
 * Desfoque de movimento: média das amostras ao longo de uma reta, como um rastro.
 * ------------------------------------------------------------------------- */

enum { MB_ANGLE, MB_DISTANCE };

static void motion_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    float angle = e->v[MB_ANGLE] * (float)M_PI / 180.0f;
    float dir_x = cosf(angle), dir_y = -sinf(angle); /* y cresce para baixo na imagem */
    int distance = px_clampi((int)lroundf(e->v[MB_DISTANCE]), 1, 999);
    int samples = distance + 1;
    float *buf = fx_to_premultiplied(src);
    float *out = px_malloc((size_t)w * (size_t)h * 4u * sizeof(float));
#pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float acc[4] = {0, 0, 0, 0};
            for (int k = 0; k < samples; ++k) {
                float t = (float)k - (float)(samples - 1) * 0.5f;
                float sample[4];
                fx_sample(buf, w, h, (float)x + 0.5f + dir_x * t, (float)y + 0.5f + dir_y * t, FX_EDGE_CLAMP,
                          sample);
                for (int c = 0; c < 4; ++c) acc[c] += sample[c];
            }
            float *o = out + ((size_t)y * w + x) * 4u;
            for (int c = 0; c < 4; ++c) o[c] = acc[c] / (float)samples;
        }
    }
    fx_from_premultiplied(out, dst);
    free(out);
    free(buf);
}

const PxEffectInfo px_fx_motion_blur = {
    .id = "motion_blur",
    .name = "Desfoque de movimento",
    .group = PX_FXG_BLUR,
    .run = motion_blur,
    .param_count = 2,
    .params = {{"angle", "Ângulo", PX_PARAM_ANGLE, -180, 180, 0, 1, "°", NULL},
               {"distance", "Distância", PX_PARAM_INT, 1, 999, 20, 1, "px", NULL}},
};

/* ---------------------------------------------------------------------------
 * Média (especificacao/22): a cor média dos pixels selecionados (peso > 127),
 * ponderada pelo alfa; o alfa de cada pixel fica como estava.
 * ------------------------------------------------------------------------- */

static void average_weighted(const PxEffect *e, const PxRaster *src, const PxMask *weight, PxRaster *dst) {
    (void)e;
    size_t n = (size_t)src->width * (size_t)src->height;
    double r = 0.0, g = 0.0, b = 0.0, a = 0.0;
#pragma omp parallel for schedule(static) reduction(+ : r, g, b, a)
    for (long long i = 0; i < (long long)n; ++i) {
        if (weight && weight->data[i] <= 127) continue;
        const uint8_t *s = src->data + i * 4;
        r += (double)s[0] * s[3];
        g += (double)s[1] * s[3];
        b += (double)s[2] * s[3];
        a += s[3];
    }
    uint8_t color[3] = {0, 0, 0};
    if (a > 0.0) {
        color[0] = (uint8_t)(r / a + 0.5);
        color[1] = (uint8_t)(g / a + 0.5);
        color[2] = (uint8_t)(b / a + 0.5);
    }
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        uint8_t *d = dst->data + i * 4;
        d[0] = color[0], d[1] = color[1], d[2] = color[2];
        d[3] = src->data[i * 4 + 3];
    }
}

static void average(const PxEffect *e, const PxRaster *src, PxRaster *dst) { average_weighted(e, src, NULL, dst); }

const PxEffectInfo px_fx_average = {
    .id = "average",
    .name = "Média",
    .group = PX_FXG_BLUR,
    .run = average,
    .run_weighted = average_weighted,
    .starts_section = true,
};

/* ---------------------------------------------------------------------------
 * Desfoque radial: média ao longo do arco (giro) ou do raio até o centro (zoom).
 * ------------------------------------------------------------------------- */

enum { RB_AMOUNT, RB_METHOD, RB_CENTER_X, RB_CENTER_Y };
#define RB_MAX_SAMPLES 96

static void radial_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    const float amount = px_clampf(e->v[RB_AMOUNT], 1.0f, 100.0f);
    const bool zoom = e->v[RB_METHOD] != 0.0f;
    const float cx = px_clampf(e->v[RB_CENTER_X], 0.0f, 100.0f) / 100.0f * (float)w;
    const float cy = px_clampf(e->v[RB_CENTER_Y], 0.0f, 100.0f) / 100.0f * (float)h;
    const float span = zoom ? amount / 200.0f : amount * (float)M_PI / 180.0f;
    float *buf = fx_to_premultiplied(src);
    float *out = px_malloc((size_t)w * (size_t)h * 4u * sizeof(float));
#pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            float rho = sqrtf(dx * dx + dy * dy);
            int samples = px_clampi((int)ceilf(rho * span) + 1, 1, RB_MAX_SAMPLES);
            float acc[4] = {0, 0, 0, 0};
            for (int k = 0; k < samples; ++k) {
                float t = samples > 1 ? (float)k / (float)(samples - 1) : 0.5f, sx, sy;
                if (zoom) {
                    float scale = 1.0f - t * span;
                    sx = cx + dx * scale;
                    sy = cy + dy * scale;
                } else {
                    float angle = (t - 0.5f) * span, c = cosf(angle), s = sinf(angle);
                    sx = cx + dx * c - dy * s;
                    sy = cy + dx * s + dy * c;
                }
                float sample[4];
                fx_sample(buf, w, h, sx, sy, FX_EDGE_CLAMP, sample);
                for (int c = 0; c < 4; ++c) acc[c] += sample[c];
            }
            float *o = out + ((size_t)y * w + x) * 4u;
            for (int c = 0; c < 4; ++c) o[c] = acc[c] / (float)samples;
        }
    }
    fx_from_premultiplied(out, dst);
    free(out);
    free(buf);
}

const PxEffectInfo px_fx_radial_blur = {
    .id = "radial_blur",
    .name = "Desfoque radial",
    .group = PX_FXG_BLUR,
    .run = radial_blur,
    .param_count = 4,
    .params = {{"amount", "Quantidade", PX_PARAM_INT, 1, 100, 10, 1, "", NULL},
               {"method", "Método", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Giro|Zoom"},
               {"center_x", "Centro horizontal", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"center_y", "Centro vertical", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL}},
};

/* ---------------------------------------------------------------------------
 * Desfoque de lente: núcleo plano no formato da abertura. Cada linha do núcleo
 * é um trecho [a, b]; a soma do trecho anda com a coluna (entra um pixel, sai
 * outro), em double, então o custo por pixel é proporcional à altura do núcleo.
 * ------------------------------------------------------------------------- */

enum { LB_RADIUS, LB_IRIS, LB_ROTATION, LB_BRIGHTNESS, LB_THRESHOLD };
#define LB_MAX_RADIUS 100

/* Trecho horizontal do núcleo na linha dy: pixels de centro dentro da abertura. */
static bool iris_row(int dy, float radius, int sides, float rotation, int *a, int *b) {
    float y = (float)dy, lo = 1e9f, hi = -1e9f;
    if (sides == 0) { /* círculo */
        float r2 = radius * radius - y * y;
        if (r2 < 0.0f) return false;
        lo = -sqrtf(r2);
        hi = -lo;
    } else {
        for (int i = 0; i < sides; ++i) {
            float t0 = rotation + 2.0f * (float)M_PI * (float)i / (float)sides;
            float t1 = rotation + 2.0f * (float)M_PI * (float)(i + 1) / (float)sides;
            float x0 = radius * sinf(t0), y0 = -radius * cosf(t0), x1 = radius * sinf(t1), y1 = -radius * cosf(t1);
            if ((y < y0 && y < y1) || (y > y0 && y > y1)) continue;
            float x = y0 == y1 ? x0 : x0 + (x1 - x0) * (y - y0) / (y1 - y0);
            if (y0 == y1) {
                lo = px_minf(lo, px_minf(x0, x1));
                hi = px_maxf(hi, px_maxf(x0, x1));
            } else {
                lo = px_minf(lo, x);
                hi = px_maxf(hi, x);
            }
        }
        if (lo > hi) return false;
    }
    *a = (int)ceilf(lo - 1e-4f);
    *b = (int)floorf(hi + 1e-4f);
    return *a <= *b;
}

static void lens_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const int w = src->width, h = src->height;
    const int r = px_clampi((int)lroundf(e->v[LB_RADIUS]), 0, LB_MAX_RADIUS);
    if (r == 0) {
        fx_copy(src, dst);
        return;
    }
    static const int sides_of[] = {3, 4, 5, 6, 7, 8, 0};
    const int sides = sides_of[px_clampi((int)lroundf(e->v[LB_IRIS]), 0, 6)];
    const float rotation = e->v[LB_ROTATION] * (float)M_PI / 180.0f;
    const float boost = 1.0f + 4.0f * px_clampf(e->v[LB_BRIGHTNESS], 0.0f, 100.0f) / 100.0f;
    const float threshold = px_clampf(e->v[LB_THRESHOLD], 0.0f, 255.0f) / 255.0f;
    int extent_a[2 * LB_MAX_RADIUS + 1], extent_b[2 * LB_MAX_RADIUS + 1];
    bool used[2 * LB_MAX_RADIUS + 1];
    double count = 0.0;
    for (int dy = -r; dy <= r; ++dy) {
        used[dy + r] = iris_row(dy, (float)r + 0.5f, sides, rotation, &extent_a[dy + r], &extent_b[dy + r]);
        if (used[dy + r]) count += extent_b[dy + r] - extent_a[dy + r] + 1;
    }
    float *buf = fx_to_premultiplied(src);
    if (boost > 1.0f) { /* realces mais fortes antes de espalhar: o "bokeh" fica brilhante */
        size_t n = (size_t)w * (size_t)h;
#pragma omp parallel for schedule(static)
        for (long long i = 0; i < (long long)n; ++i)
            if (src->data[i * 4 + 3] && fx_luma(src->data + i * 4) >= threshold)
                for (int c = 0; c < 3; ++c) buf[i * 4 + c] *= boost;
    }
    float *out = px_malloc((size_t)w * (size_t)h * 4u * sizeof(float));
#pragma omp parallel
    {
        double *acc = px_malloc((size_t)w * 4u * sizeof(double));
#pragma omp for schedule(dynamic, 4)
        for (int y = 0; y < h; ++y) {
            for (size_t i = 0; i < (size_t)w * 4u; ++i) acc[i] = 0.0;
            for (int dy = -r; dy <= r; ++dy) {
                if (!used[dy + r]) continue;
                const int a = extent_a[dy + r], b = extent_b[dy + r];
                const float *row = buf + (size_t)px_clampi(y + dy, 0, h - 1) * (size_t)w * 4u;
                double s[4] = {0, 0, 0, 0};
                for (int i = a; i <= b; ++i)
                    for (int c = 0; c < 4; ++c) s[c] += row[(size_t)px_clampi(i, 0, w - 1) * 4u + (size_t)c];
                for (int x = 0; x < w; ++x) {
                    double *o = acc + (size_t)x * 4u;
                    const float *in = row + (size_t)px_clampi(x + b + 1, 0, w - 1) * 4u;
                    const float *gone = row + (size_t)px_clampi(x + a, 0, w - 1) * 4u;
                    for (int c = 0; c < 4; ++c) {
                        o[c] += s[c];
                        s[c] += (double)in[c] - (double)gone[c];
                    }
                }
            }
            float *o = out + (size_t)y * (size_t)w * 4u;
            for (size_t i = 0; i < (size_t)w * 4u; ++i) o[i] = (float)(acc[i] / count);
        }
        free(acc);
    }
    fx_from_premultiplied(out, dst);
    free(out);
    free(buf);
}

const PxEffectInfo px_fx_lens_blur = {
    .id = "lens_blur",
    .name = "Desfoque de lente",
    .group = PX_FXG_BLUR,
    .run = lens_blur,
    .param_count = 5,
    .params = {{"radius", "Raio", PX_PARAM_INT, 0, LB_MAX_RADIUS, 15, 1, "px", NULL},
               {"iris", "Abertura", PX_PARAM_CHOICE, 0, 6, 3, 1, "",
                "Triângulo|Quadrado|Pentágono|Hexágono|Heptágono|Octógono|Círculo"},
               {"rotation", "Rotação da abertura", PX_PARAM_ANGLE, 0, 360, 0, 1, "°", NULL},
               {"brightness", "Brilho dos realces", PX_PARAM_INT, 0, 100, 0, 1, "", NULL},
               {"threshold", "Limiar dos realces", PX_PARAM_INT, 0, 255, 255, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Inclinação-deslocamento e íris: o raio do desfoque varia com a posição. A
 * imagem é misturada com três desfoques gaussianos (σ/4, σ/2 e σ), interpolando
 * linearmente pelo raio pedido em cada pixel.
 * ------------------------------------------------------------------------- */

typedef float (*BlurFraction)(const void *ctx, float x, float y); /* 0 = nítido, 1 = desfoque inteiro */

static void variable_blur(const PxRaster *src, PxRaster *dst, float sigma, BlurFraction fraction, const void *ctx) {
    if (sigma < 0.1f) {
        fx_copy(src, dst);
        return;
    }
    static const float levels[4] = {0.0f, 0.25f, 0.5f, 1.0f};
    PxRaster *blurred[4] = {(PxRaster *)src, NULL, NULL};
    for (int k = 1; k < 4; ++k) {
        blurred[k] = px_raster_new(src->width, src->height);
        px_gaussian_blur(src, blurred[k], sigma * levels[k]);
    }
#pragma omp parallel for schedule(static)
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            float f = px_clamp01(fraction(ctx, (float)x + 0.5f, (float)y + 0.5f));
            int k = 0;
            while (k < 2 && f > levels[k + 1]) ++k;
            float t = (f - levels[k]) / (levels[k + 1] - levels[k]);
            const uint8_t *p = px_raster_at(blurred[k], x, y), *q = px_raster_at(blurred[k + 1], x, y);
            float pa = px_unit(p[3]), qa = px_unit(q[3]), a = pa + (qa - pa) * t;
            uint8_t *d = px_raster_at(dst, x, y);
            for (int c = 0; c < 3; ++c) {
                float premul = px_unit(p[c]) * pa + (px_unit(q[c]) * qa - px_unit(p[c]) * pa) * t;
                d[c] = a > 1e-6f ? px_byte(premul / a) : 0;
            }
            d[3] = px_byte(a);
        }
    }
    for (int k = 1; k < 4; ++k) px_raster_release(blurred[k]);
}

enum { TS_BLUR, TS_CENTER, TS_ANGLE, TS_FOCUS, TS_TRANSITION };

typedef struct TiltShift {
    float cx, cy, nx, ny, focus, transition;
} TiltShift;

static float tilt_fraction(const void *ctx, float x, float y) {
    const TiltShift *t = ctx;
    float d = fabsf((x - t->cx) * t->nx + (y - t->cy) * t->ny);
    return (d - t->focus) / t->transition;
}

static void tilt_shift(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const float half = (float)src->height * 0.5f;
    const float angle = px_clampf(e->v[TS_ANGLE], -90.0f, 90.0f) * (float)M_PI / 180.0f;
    TiltShift t = {
        .cx = (float)src->width * 0.5f,
        .cy = px_clampf(e->v[TS_CENTER], 0.0f, 100.0f) / 100.0f * (float)src->height,
        .nx = -sinf(angle),
        .ny = cosf(angle),
        .focus = px_clampf(e->v[TS_FOCUS], 0.0f, 100.0f) / 100.0f * half,
        .transition = px_maxf(1.0f, px_clampf(e->v[TS_TRANSITION], 0.0f, 100.0f) / 100.0f * half),
    };
    variable_blur(src, dst, px_clampf(e->v[TS_BLUR], 0.0f, 100.0f), tilt_fraction, &t);
}

const PxEffectInfo px_fx_tilt_shift = {
    .id = "tilt_shift",
    .name = "Inclinação-deslocamento",
    .group = PX_FXG_BLUR,
    .run = tilt_shift,
    .param_count = 5,
    .params = {{"blur", "Desfoque", PX_PARAM_INT, 0, 100, 15, 1, "px", NULL},
               {"center", "Centro", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"angle", "Ângulo", PX_PARAM_ANGLE, -90, 90, 0, 1, "°", NULL},
               {"focus", "Faixa nítida", PX_PARAM_INT, 0, 100, 20, 1, "%", NULL},
               {"transition", "Transição", PX_PARAM_INT, 0, 100, 30, 1, "%", NULL}},
};

enum { IB_BLUR, IB_CENTER_X, IB_CENTER_Y, IB_RADIUS_X, IB_RADIUS_Y, IB_TRANSITION };

typedef struct Iris {
    float cx, cy, rx, ry, inner;
} Iris;

static float iris_fraction(const void *ctx, float x, float y) {
    const Iris *i = ctx;
    float dx = (x - i->cx) / i->rx, dy = (y - i->cy) / i->ry;
    float q = sqrtf(dx * dx + dy * dy);
    return i->inner >= 1.0f ? (q > 1.0f ? 1.0f : 0.0f) : (q - i->inner) / (1.0f - i->inner);
}

static void iris_blur(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    Iris i = {
        .cx = px_clampf(e->v[IB_CENTER_X], 0.0f, 100.0f) / 100.0f * (float)src->width,
        .cy = px_clampf(e->v[IB_CENTER_Y], 0.0f, 100.0f) / 100.0f * (float)src->height,
        .rx = px_maxf(1.0f, px_clampf(e->v[IB_RADIUS_X], 1.0f, 100.0f) / 100.0f * (float)src->width * 0.5f),
        .ry = px_maxf(1.0f, px_clampf(e->v[IB_RADIUS_Y], 1.0f, 100.0f) / 100.0f * (float)src->height * 0.5f),
        .inner = 1.0f - px_clampf(e->v[IB_TRANSITION], 0.0f, 100.0f) / 100.0f,
    };
    variable_blur(src, dst, px_clampf(e->v[IB_BLUR], 0.0f, 100.0f), iris_fraction, &i);
}

const PxEffectInfo px_fx_iris_blur = {
    .id = "iris_blur",
    .name = "Desfoque de íris",
    .group = PX_FXG_BLUR,
    .run = iris_blur,
    .param_count = 6,
    .params = {{"blur", "Desfoque", PX_PARAM_INT, 0, 100, 15, 1, "px", NULL},
               {"center_x", "Centro horizontal", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"center_y", "Centro vertical", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"radius_x", "Raio horizontal", PX_PARAM_INT, 1, 100, 50, 1, "%", NULL},
               {"radius_y", "Raio vertical", PX_PARAM_INT, 1, 100, 50, 1, "%", NULL},
               {"transition", "Transição", PX_PARAM_INT, 0, 100, 40, 1, "%", NULL}},
};
