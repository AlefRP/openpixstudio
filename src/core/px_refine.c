/*
 * px_refine.c — refinar seleção (especificacao/24).
 *
 * Faixa: pixels a até `radius` da borda (limiar 0,5) pela transformada de
 * distância. Nela, o alfa sai das cores médias locais da frente e do fundo
 * (trimapa a partir da seleção) e passa pelo filtro guiado em cores: em cada
 * janela, alfa ≈ a·cor + b (mínimos quadrados com regularização ε), e a média
 * dos (a, b) das janelas dá o resultado — a borda segue as bordas da imagem
 * (cabelo, pelo) sem sair da faixa.
 */
#include "px_refine.h"

#include "px_blur.h"
#include "px_style.h" /* px_distance_transform */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GUIDE_EPS 1e-4f

void px_refine_defaults(PxRefineOptions *o) { memset(o, 0, sizeof *o); }

static bool in_range(float v, float lo, float hi) { return isfinite(v) && v >= lo && v <= hi; }

bool px_refine_valid(const PxRefineOptions *o) {
    return o && in_range(o->radius, 0.0f, PX_REFINE_MAX_RADIUS) && in_range(o->smooth, 0.0f, 100.0f) &&
           in_range(o->feather, 0.0f, PX_REFINE_MAX_RADIUS) && in_range(o->contrast, 0.0f, 100.0f) &&
           in_range(o->shift, -PX_REFINE_MAX_SHIFT, PX_REFINE_MAX_SHIFT);
}

/* Média em janela (2r+1)² recortada pela área, separável, com somas corridas. */
static void box_mean(const float *src, float *dst, int w, int h, int r, float *tmp) {
    for (int y = 0; y < h; ++y) {
        const float *row = src + (size_t)y * w;
        float *out = tmp + (size_t)y * w;
        double sum = 0.0;
        int count = 0;
        for (int x = 0; x <= r && x < w; ++x) sum += row[x], ++count;
        for (int x = 0; x < w; ++x) {
            out[x] = (float)(sum / count);
            const int add = x + r + 1, drop = x - r;
            if (add < w) sum += row[add], ++count;
            if (drop >= 0) sum -= row[drop], --count;
        }
    }
    for (int x = 0; x < w; ++x) {
        double sum = 0.0;
        int count = 0;
        for (int y = 0; y <= r && y < h; ++y) sum += tmp[(size_t)y * w + x], ++count;
        for (int y = 0; y < h; ++y) {
            dst[(size_t)y * w + x] = (float)(sum / count);
            const int add = y + r + 1, drop = y - r;
            if (add < h) sum += tmp[(size_t)add * w + x], ++count;
            if (drop >= 0) sum -= tmp[(size_t)drop * w + x], --count;
        }
    }
}

/*
 * Filtro guiado em cores sobre a área `w` × `h`: I = 3 planos (0..1), p = alfa;
 * resultado em `q`.
 */
static void guided_filter(float *const I[3], const float *p, float *q, int w, int h, int r) {
    const size_t n = (size_t)w * (size_t)h;
    enum { MEAN_I = 0, MEAN_P = 3, CORR_II = 4, CORR_IP = 10, PLANES = 13 };
    float *plane[PLANES], *tmp = px_malloc(n * sizeof(float)), *prod = px_malloc(n * sizeof(float));
    for (int k = 0; k < PLANES; ++k) plane[k] = px_malloc(n * sizeof(float));
    for (int c = 0; c < 3; ++c) box_mean(I[c], plane[MEAN_I + c], w, h, r, tmp);
    box_mean(p, plane[MEAN_P], w, h, r, tmp);
    static const int pair[6][2] = {{0, 0}, {0, 1}, {0, 2}, {1, 1}, {1, 2}, {2, 2}};
    for (int k = 0; k < 6; ++k) {
        for (size_t i = 0; i < n; ++i) prod[i] = I[pair[k][0]][i] * I[pair[k][1]][i];
        box_mean(prod, plane[CORR_II + k], w, h, r, tmp);
    }
    for (int c = 0; c < 3; ++c) {
        for (size_t i = 0; i < n; ++i) prod[i] = I[c][i] * p[i];
        box_mean(prod, plane[CORR_IP + c], w, h, r, tmp);
    }
    /* a (3 planos) e b por janela, reaproveitando os planos de correlação */
    float *a[3] = {plane[CORR_II + 0], plane[CORR_II + 1], plane[CORR_II + 2]}, *b = plane[CORR_II + 3];
#pragma omp parallel for schedule(static)
    for (long long li = 0; li < (long long)n; ++li) {
        const size_t i = (size_t)li;
        const float m[3] = {plane[MEAN_I][i], plane[MEAN_I + 1][i], plane[MEAN_I + 2][i]}, mp = plane[MEAN_P][i];
        /* covariância de I (simétrica) + ε na diagonal */
        const float s00 = plane[CORR_II][i] - m[0] * m[0] + GUIDE_EPS, s01 = plane[CORR_II + 1][i] - m[0] * m[1];
        const float s02 = plane[CORR_II + 2][i] - m[0] * m[2], s11 = plane[CORR_II + 3][i] - m[1] * m[1] + GUIDE_EPS;
        const float s12 = plane[CORR_II + 4][i] - m[1] * m[2], s22 = plane[CORR_II + 5][i] - m[2] * m[2] + GUIDE_EPS;
        const float cp[3] = {plane[CORR_IP][i] - m[0] * mp, plane[CORR_IP + 1][i] - m[1] * mp,
                             plane[CORR_IP + 2][i] - m[2] * mp};
        /* inversa por cofatores */
        const float c00 = s11 * s22 - s12 * s12, c01 = s02 * s12 - s01 * s22, c02 = s01 * s12 - s02 * s11;
        const float c11 = s00 * s22 - s02 * s02, c12 = s01 * s02 - s00 * s12, c22 = s00 * s11 - s01 * s01;
        const float det = s00 * c00 + s01 * c01 + s02 * c02;
        float ak[3] = {0, 0, 0};
        if (fabsf(det) > 1e-12f) {
            const float inv = 1.0f / det;
            ak[0] = (c00 * cp[0] + c01 * cp[1] + c02 * cp[2]) * inv;
            ak[1] = (c01 * cp[0] + c11 * cp[1] + c12 * cp[2]) * inv;
            ak[2] = (c02 * cp[0] + c12 * cp[1] + c22 * cp[2]) * inv;
        }
        const float bk = mp - ak[0] * m[0] - ak[1] * m[1] - ak[2] * m[2];
        a[0][i] = ak[0];
        a[1][i] = ak[1];
        a[2][i] = ak[2];
        b[i] = bk;
    }
    for (int c = 0; c < 3; ++c) box_mean(a[c], plane[MEAN_I + c], w, h, r, tmp); /* médias de a */
    box_mean(b, plane[MEAN_P], w, h, r, tmp);
    for (size_t i = 0; i < n; ++i)
        q[i] = plane[MEAN_I][i] * I[0][i] + plane[MEAN_I + 1][i] * I[1][i] + plane[MEAN_I + 2][i] * I[2][i] +
               plane[MEAN_P][i];
    for (int k = 0; k < PLANES; ++k) free(plane[k]);
    free(tmp);
    free(prod);
}

/*
 * Faixa da borda (trimapa): dentro a mais de `radius` da borda = frente certa,
 * fora a mais de `radius` = fundo certo, o resto = faixa. Na faixa, a cor média
 * local da frente (F) e do fundo (B) numa janela de ~1,5 raio dá
 * alfa = ((I − B)·(F − B)) / |F − B|² — o pixel visto como mistura das duas; onde
 * F e B quase não diferem vale a seleção original. O filtro guiado (janela curta)
 * limpa o ruído seguindo as bordas da imagem, e a faixa se mistura à seleção na
 * beirada.
 */
static void refine_band(float *m, int w, int h, const PxRaster *image, float radius) {
    const size_t n = (size_t)w * (size_t)h;
    uint8_t *inside = px_malloc(n), *outside = px_malloc(n);
    for (size_t i = 0; i < n; ++i) {
        inside[i] = m[i] >= 0.5f;
        outside[i] = !inside[i];
    }
    float *d_out = px_malloc(n * sizeof(float)), *d_in = px_malloc(n * sizeof(float));
    px_distance_transform(inside, w, h, radius + 2.0f, d_out);  /* fora: distância até dentro */
    px_distance_transform(outside, w, h, radius + 2.0f, d_in); /* dentro: distância até fora */
    const int sample = px_maxi(3, (int)ceilf(radius * 1.5f) + 2); /* janela das cores de frente e fundo */
    const int r = px_maxi(1, (int)lrintf(radius / 6.0f));         /* janela do filtro guiado */
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)y * w + x;
            if ((inside[i] ? d_in[i] : d_out[i]) <= radius) {
                x0 = px_mini(x0, x), x1 = px_maxi(x1, x), y0 = px_mini(y0, y), y1 = px_maxi(y1, y);
            }
        }
    if (x1 >= 0) {
        const int margin = sample + 2 * r + 1;
        const PxRect box = px_rect_intersect(
            px_rect(x0 - margin, y0 - margin, x1 - x0 + 1 + 2 * margin, y1 - y0 + 1 + 2 * margin), px_rect(0, 0, w, h));
        const size_t bn = (size_t)box.w * (size_t)box.h;
        float *I[3], *fg = px_malloc(bn * sizeof(float)), *bg = px_malloc(bn * sizeof(float));
        float *alpha = px_malloc(bn * sizeof(float)), *q = px_malloc(bn * sizeof(float));
        float *tmp = px_malloc(bn * sizeof(float)), *prod = px_malloc(bn * sizeof(float));
        float *mean_f[3], *mean_b[3], *count_f = px_malloc(bn * sizeof(float)), *count_b = px_malloc(bn * sizeof(float));
        for (int c = 0; c < 3; ++c) {
            I[c] = px_malloc(bn * sizeof(float));
            mean_f[c] = px_malloc(bn * sizeof(float));
            mean_b[c] = px_malloc(bn * sizeof(float));
        }
        for (int y = 0; y < box.h; ++y)
            for (int x = 0; x < box.w; ++x) {
                const size_t j = (size_t)y * box.w + x, i = (size_t)(box.y + y) * w + (size_t)(box.x + x);
                const uint8_t *px = px_raster_at(image, box.x + x, box.y + y);
                const float a = px[3] / 255.0f; /* cor sobre preto: transparente guia como escuro */
                for (int c = 0; c < 3; ++c) I[c][j] = px[c] / 255.0f * a;
                fg[j] = inside[i] && d_in[i] > radius;
                bg[j] = !inside[i] && d_out[i] > radius;
            }
        box_mean(fg, count_f, box.w, box.h, sample, tmp);
        box_mean(bg, count_b, box.w, box.h, sample, tmp);
        for (int c = 0; c < 3; ++c) {
            for (size_t j = 0; j < bn; ++j) prod[j] = I[c][j] * fg[j];
            box_mean(prod, mean_f[c], box.w, box.h, sample, tmp);
            for (size_t j = 0; j < bn; ++j) prod[j] = I[c][j] * bg[j];
            box_mean(prod, mean_b[c], box.w, box.h, sample, tmp);
        }
        for (int y = 0; y < box.h; ++y)
            for (int x = 0; x < box.w; ++x) {
                const size_t j = (size_t)y * box.w + x, i = (size_t)(box.y + y) * w + (size_t)(box.x + x);
                float value = m[i];
                if (fg[j]) value = 1.0f;
                else if (bg[j]) value = 0.0f;
                else if (count_f[j] > 1e-6f && count_b[j] > 1e-6f) {
                    float dot = 0.0f, len = 0.0f;
                    for (int c = 0; c < 3; ++c) {
                        const float f = mean_f[c][j] / count_f[j], b = mean_b[c][j] / count_b[j];
                        dot += (I[c][j] - b) * (f - b);
                        len += (f - b) * (f - b);
                    }
                    if (len > 4e-3f) value = px_clamp01(dot / len); /* frente e fundo distinguíveis */
                }
                alpha[j] = value;
            }
        guided_filter(I, alpha, q, box.w, box.h, r);
        const float ramp = px_maxf(1.0f, radius * 0.25f);
        for (int y = 0; y < box.h; ++y)
            for (int x = 0; x < box.w; ++x) {
                const size_t j = (size_t)y * box.w + x, i = (size_t)(box.y + y) * w + (size_t)(box.x + x);
                const float dist = inside[i] ? d_in[i] : d_out[i];
                const float t = px_clamp01((radius - dist) / ramp + 0.5f);
                if (t > 0.0f) m[i] += (px_clamp01(q[j]) - m[i]) * t;
            }
        for (int c = 0; c < 3; ++c) {
            free(I[c]);
            free(mean_f[c]);
            free(mean_b[c]);
        }
        free(fg), free(bg), free(alpha), free(q), free(tmp), free(prod), free(count_f), free(count_b);
    }
    free(inside);
    free(outside);
    free(d_out);
    free(d_in);
}

static void apply_contrast(float *m, size_t n, float contrast) {
    const float k = 1.0f / (1.0f - 0.99f * contrast / 100.0f);
    for (size_t i = 0; i < n; ++i) m[i] = px_clamp01((m[i] - 0.5f) * k + 0.5f);
}

/* Borda para fora (+) ou para dentro (−), preservando a suavidade que já houver. */
static void apply_shift(float *m, int w, int h, float shift) {
    const size_t n = (size_t)w * (size_t)h;
    const float amount = fabsf(shift);
    uint8_t *sites = px_malloc(n);
    for (size_t i = 0; i < n; ++i) sites[i] = shift > 0.0f ? m[i] >= 0.5f : m[i] < 0.5f;
    float *d = px_malloc(n * sizeof(float));
    px_distance_transform(sites, w, h, amount + 2.0f, d);
    for (size_t i = 0; i < n; ++i) {
        const float cover = px_clamp01(amount + 0.5f - d[i]); /* até `amount` px do lado de lá */
        m[i] = shift > 0.0f ? px_maxf(m[i], cover) : px_minf(m[i], 1.0f - cover);
    }
    free(sites);
    free(d);
}

PxMask *px_mask_refine(const PxMask *selection, const PxRaster *image, const PxRefineOptions *o) {
    if (!selection || !image || !px_refine_valid(o) || image->width != selection->width ||
        image->height != selection->height)
        return NULL;
    const int w = selection->width, h = selection->height;
    const size_t n = (size_t)w * (size_t)h;
    float *m = px_malloc(n * sizeof(float));
    for (size_t i = 0; i < n; ++i) m[i] = selection->data[i] / 255.0f;
    if (o->radius >= 0.5f) refine_band(m, w, h, image, o->radius);
    if (o->smooth > 0.0f) { /* desfoque curto (σ até 4 px) e um contraste que devolve a borda firme */
        px_blur_gaussian(m, w, h, 1, o->smooth * 0.04f);
        apply_contrast(m, n, o->smooth * 0.5f);
    }
    if (o->feather > 0.0f) px_blur_gaussian(m, w, h, 1, o->feather * 0.5f);
    if (o->contrast > 0.0f) apply_contrast(m, n, o->contrast);
    if (fabsf(o->shift) >= 0.5f) apply_shift(m, w, h, o->shift);
    PxMask *out = px_mask_new(w, h);
    for (size_t i = 0; i < n; ++i) out->data[i] = px_byte(m[i]);
    free(m);
    return out;
}
