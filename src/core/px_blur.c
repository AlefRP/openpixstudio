#include "px_blur.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Desfoque de caixa com somas acumuladas: ao andar um pixel, soma-se o valor
 * que entra na janela e subtrai-se o que sai. Custo constante por pixel,
 * qualquer que seja o raio.
 * ------------------------------------------------------------------------- */

static void box_horizontal(float *buf, int w, int h, int ch, int r) {
    const float inv = 1.0f / (float)(2 * r + 1);
    const size_t row_floats = (size_t)w * (size_t)ch;
#pragma omp parallel
    {
        float *line = px_malloc(row_floats * sizeof(float));
        float *acc = px_malloc((size_t)ch * sizeof(float));
#pragma omp for schedule(static)
        for (int y = 0; y < h; ++y) {
            float *row = buf + (size_t)y * row_floats;
            memset(acc, 0, (size_t)ch * sizeof(float));
            for (int i = -r; i <= r; ++i) {
                const float *p = row + (size_t)px_clampi(i, 0, w - 1) * ch;
                for (int c = 0; c < ch; ++c) acc[c] += p[c];
            }
            for (int x = 0; x < w; ++x) {
                const float *add = row + (size_t)px_clampi(x + r + 1, 0, w - 1) * ch;
                const float *sub = row + (size_t)px_clampi(x - r, 0, w - 1) * ch;
                for (int c = 0; c < ch; ++c) {
                    line[(size_t)x * ch + c] = acc[c] * inv;
                    acc[c] += add[c] - sub[c];
                }
            }
            memcpy(row, line, row_floats * sizeof(float));
        }
        free(line);
        free(acc);
    }
}

static void box_vertical(float *buf, int w, int h, int ch, int r) {
    const float inv = 1.0f / (float)(2 * r + 1);
    const int B = 64; /* colunas por bloco: cada thread varre um bloco de cima a baixo */
    const int blocks = (w + B - 1) / B;
#pragma omp parallel
    {
        float *out = px_malloc((size_t)h * B * ch * sizeof(float));
        float *acc = px_malloc((size_t)B * ch * sizeof(float));
#pragma omp for schedule(dynamic, 1)
        for (int b = 0; b < blocks; ++b) {
            int x0 = b * B, bw = px_mini(B, w - x0), n = bw * ch;
            memset(acc, 0, (size_t)n * sizeof(float));
            for (int i = -r; i <= r; ++i) {
                const float *row = buf + ((size_t)px_clampi(i, 0, h - 1) * w + x0) * ch;
                for (int k = 0; k < n; ++k) acc[k] += row[k];
            }
            for (int y = 0; y < h; ++y) {
                float *o = out + (size_t)y * n;
                const float *add = buf + ((size_t)px_clampi(y + r + 1, 0, h - 1) * w + x0) * ch;
                const float *sub = buf + ((size_t)px_clampi(y - r, 0, h - 1) * w + x0) * ch;
                for (int k = 0; k < n; ++k) {
                    o[k] = acc[k] * inv;
                    acc[k] += add[k] - sub[k];
                }
            }
            for (int y = 0; y < h; ++y)
                memcpy(buf + ((size_t)y * w + x0) * ch, out + (size_t)y * n, (size_t)n * sizeof(float));
        }
        free(out);
        free(acc);
    }
}

void px_blur_box(float *buf, int width, int height, int channels, int radius) {
    radius = px_clampi(radius, 0, 500);
    if (radius <= 0 || width < 1 || height < 1 || channels < 1) return;
    box_horizontal(buf, width, height, channels, radius);
    box_vertical(buf, width, height, channels, radius);
}

/* ---------------------------------------------------------------------------
 * Gaussiano
 * ------------------------------------------------------------------------- */

/* Convolução exata e separável: primeiro nas linhas, depois nas colunas. */
static void gaussian_exact(float *buf, int w, int h, int ch, float sigma) {
    int r = (int)ceilf(sigma * 3.0f);
    if (r < 1) return;
    float *k = px_malloc((size_t)(2 * r + 1) * sizeof(float));
    float sum = 0.0f;
    for (int i = -r; i <= r; ++i) {
        k[i + r] = expf(-(float)(i * i) / (2.0f * sigma * sigma));
        sum += k[i + r];
    }
    for (int i = 0; i <= 2 * r; ++i) k[i] /= sum;

    float *tmp = px_malloc((size_t)w * (size_t)h * (size_t)ch * sizeof(float));
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        const float *row = buf + (size_t)y * w * ch;
        float *out = tmp + (size_t)y * w * ch;
        for (int x = 0; x < w; ++x) {
            for (int c = 0; c < ch; ++c) out[(size_t)x * ch + c] = 0.0f;
            for (int i = -r; i <= r; ++i) {
                const float *p = row + (size_t)px_clampi(x + i, 0, w - 1) * ch;
                for (int c = 0; c < ch; ++c) out[(size_t)x * ch + c] += p[c] * k[i + r];
            }
        }
    }
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        float *out = buf + (size_t)y * w * ch;
        for (int x = 0; x < w; ++x) {
            for (int c = 0; c < ch; ++c) out[(size_t)x * ch + c] = 0.0f;
            for (int i = -r; i <= r; ++i) {
                const float *p = tmp + ((size_t)px_clampi(y + i, 0, h - 1) * w + x) * ch;
                for (int c = 0; c < ch; ++c) out[(size_t)x * ch + c] += p[c] * k[i + r];
            }
        }
    }
    free(tmp);
    free(k);
}

/* Três desfoques de caixa cujas larguras aproximam uma gaussiana de desvio sigma. */
static void gaussian_boxes(float *buf, int w, int h, int ch, float sigma) {
    const int n = 3;
    float ideal = sqrtf(12.0f * sigma * sigma / n + 1.0f);
    int wl = (int)floorf(ideal);
    if (wl % 2 == 0) wl--;
    int wu = wl + 2;
    float m_ideal = (12.0f * sigma * sigma - n * wl * wl - 4.0f * n * wl - 3.0f * n) / (-4.0f * wl - 4.0f);
    int m = (int)lroundf(m_ideal);
    for (int i = 0; i < n; ++i) {
        int r = ((i < m ? wl : wu) - 1) / 2;
        if (r <= 0) continue;
        box_horizontal(buf, w, h, ch, r);
        box_vertical(buf, w, h, ch, r);
    }
}

void px_blur_gaussian(float *buf, int width, int height, int channels, float sigma) {
    if (width < 1 || height < 1 || channels < 1 || !isfinite(sigma)) return;
    sigma = px_clampf(sigma, 0.0f, 250.0f);
    if (sigma < 0.1f) return;
    if (sigma < 2.0f) gaussian_exact(buf, width, height, channels, sigma);
    else gaussian_boxes(buf, width, height, channels, sigma);
}
