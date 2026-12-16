/*
 * fx_local_tone.c — ajustes de tom que olham a vizinhança (especificacao/22):
 * Sombras/Realces e Tonalização HDR. A média local da luma é um desfoque
 * gaussiano em alfa pré-multiplicado, para que pixels transparentes não puxem
 * a média; o alcance declarado em px_effect_reach cobre o desfoque.
 */
#include "fx_common.h"

#include <math.h>
#include <stdlib.h>

/* Média local de `plane` (w × h) ponderada pelo alfa de src: Σ v·a / Σ a. */
static float *local_mean(const PxRaster *src, const float *plane, float sigma) {
    const int w = src->width, h = src->height;
    size_t n = (size_t)w * (size_t)h;
    float *weighted = px_malloc(n * sizeof(float)), *alpha = px_malloc(n * sizeof(float));
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        float a = px_unit(src->data[i * 4 + 3]);
        weighted[i] = plane[i] * a;
        alpha[i] = a;
    }
    fx_blur_plane(weighted, w, h, sigma);
    fx_blur_plane(alpha, w, h, sigma);
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) weighted[i] = alpha[i] > 1e-4f ? weighted[i] / alpha[i] : plane[i];
    free(alpha);
    return weighted;
}

/* ---------------------------------------------------------------------------
 * Sombras/Realces: clareia onde a vizinhança é escura e escurece onde é clara.
 * ------------------------------------------------------------------------- */

enum { SH_S_AMOUNT, SH_S_TONE, SH_S_RADIUS, SH_H_AMOUNT, SH_H_TONE, SH_H_RADIUS, SH_COLOR, SH_MIDTONE };

static void shadows_highlights(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const float qs = px_clampf(e->v[SH_S_AMOUNT], 0.0f, 100.0f) / 100.0f;
    const float ts = px_clampf(e->v[SH_S_TONE], 0.0f, 100.0f) / 100.0f;
    const float qh = px_clampf(e->v[SH_H_AMOUNT], 0.0f, 100.0f) / 100.0f;
    const float th = px_clampf(e->v[SH_H_TONE], 0.0f, 100.0f) / 100.0f;
    const float color = px_clampf(e->v[SH_COLOR], -100.0f, 100.0f) / 100.0f;
    const float contrast = px_clampf(e->v[SH_MIDTONE], -100.0f, 100.0f) / 100.0f;
    const bool shadows = qs > 0.0f && ts > 0.0f, highlights = qh > 0.0f && th > 0.0f;
    if (!shadows && !highlights && contrast == 0.0f) {
        fx_copy(src, dst);
        return;
    }
    const float rs = px_clampf(e->v[SH_S_RADIUS], 0.0f, 250.0f), rh = px_clampf(e->v[SH_H_RADIUS], 0.0f, 250.0f);
    float *luma = fx_luma_plane(src);
    float *mean_s = shadows ? local_mean(src, luma, rs) : NULL;
    float *mean_h = highlights ? (shadows && rh == rs ? mean_s : local_mean(src, luma, rh)) : NULL;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float l = luma[i], out = l;
        if (shadows && mean_s[i] < ts) {
            float w = 1.0f - mean_s[i] / ts;
            out += qs * w * w * (1.0f - out) * 0.8f;
        }
        if (highlights && 1.0f - mean_h[i] < th) {
            float w = 1.0f - (1.0f - mean_h[i]) / th;
            out -= qh * w * w * out * 0.8f;
        }
        if (contrast != 0.0f) out += contrast * (out - 0.5f) * 4.0f * out * (1.0f - out);
        out = px_clamp01(out);
        float chroma = 1.0f + color * px_minf(1.0f, fabsf(out - l) * 4.0f);
        for (int c = 0; c < 3; ++c) d[c] = px_byte(out + (px_unit(s[c]) - l) * chroma);
        d[3] = s[3];
    }
    if (mean_h != mean_s) free(mean_h);
    free(mean_s);
    free(luma);
}

const PxEffectInfo px_fx_shadows_highlights = {
    .id = "shadows_highlights",
    .name = "Sombras/Realces",
    .group = PX_FXG_ADJUST,
    .run = shadows_highlights,
    .param_count = 8,
    .params = {{"shadow_amount", "Sombras: quantidade", PX_PARAM_INT, 0, 100, 35, 1, "%", NULL},
               {"shadow_tone", "Sombras: tons", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"shadow_radius", "Sombras: raio", PX_PARAM_INT, 0, 250, 30, 1, "px", NULL},
               {"highlight_amount", "Realces: quantidade", PX_PARAM_INT, 0, 100, 0, 1, "%", NULL},
               {"highlight_tone", "Realces: tons", PX_PARAM_INT, 0, 100, 50, 1, "%", NULL},
               {"highlight_radius", "Realces: raio", PX_PARAM_INT, 0, 250, 30, 1, "px", NULL},
               {"color_correction", "Correção de cor", PX_PARAM_INT, -100, 100, 20, 1, "", NULL},
               {"midtone_contrast", "Contraste dos meios-tons", PX_PARAM_INT, -100, 100, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Tonalização HDR: comprime a "base" (luma desfocada, em log) e reforça o
 * detalhe, que é a diferença entre a luma e a base.
 * ------------------------------------------------------------------------- */

enum { HDR_RADIUS, HDR_STRENGTH, HDR_GAMMA, HDR_EXPOSURE, HDR_DETAIL, HDR_VIBRANCE, HDR_SATURATION };

#define HDR_EPS (1.0f / 255.0f)

static void hdr_toning(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const float sigma = px_clampf(e->v[HDR_RADIUS], 1.0f, 500.0f);
    const float strength = px_clampf(e->v[HDR_STRENGTH], 0.1f, 4.0f);
    const float gamma = px_clampf(e->v[HDR_GAMMA], 0.1f, 2.0f);
    const float exposure = px_clampf(e->v[HDR_EXPOSURE], -5.0f, 5.0f) * 0.69314718f;
    const float detail = 1.0f + px_clampf(e->v[HDR_DETAIL], -100.0f, 300.0f) / 100.0f;
    const float vib = px_clampf(e->v[HDR_VIBRANCE], -100.0f, 100.0f) / 100.0f;
    const float sat = px_clampf(e->v[HDR_SATURATION], -100.0f, 100.0f) / 100.0f;
    const float anchor = logf(0.5f);
    size_t n = (size_t)src->width * (size_t)src->height;
    float *log_luma = fx_luma_plane(src);
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) log_luma[i] = logf(log_luma[i] + HDR_EPS);
    float *base = local_mean(src, log_luma, sigma);
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float b = base[i], value = log_luma[i];
        float mapped = anchor + (b - anchor) / (1.0f + strength) + (value - b) * detail + exposure;
        float l = expf(value) - HDR_EPS, out = px_clamp01(expf(mapped) - HDR_EPS);
        out = powf(out, 1.0f / gamma);
        float ratio = out / px_maxf(l, HDR_EPS);
        float rgb[3];
        for (int c = 0; c < 3; ++c) rgb[c] = px_clamp01(l > HDR_EPS ? px_unit(s[c]) * ratio : out);
        float mx = px_maxf(rgb[0], px_maxf(rgb[1], rgb[2])), mn = px_minf(rgb[0], px_minf(rgb[1], rgb[2]));
        float current = mx > 1e-5f ? (mx - mn) / mx : 0.0f;
        float factor = (1.0f + vib * (1.0f - current)) * (1.0f + sat);
        float gray = fx_luma_f(rgb[0], rgb[1], rgb[2]);
        for (int c = 0; c < 3; ++c) d[c] = px_byte(gray + (rgb[c] - gray) * factor);
        d[3] = s[3];
    }
    free(base);
    free(log_luma);
}

const PxEffectInfo px_fx_hdr_toning = {
    .id = "hdr_toning",
    .name = "Tonalização HDR",
    .group = PX_FXG_ADJUST,
    .run = hdr_toning,
    .param_count = 7,
    .params = {{"radius", "Raio", PX_PARAM_INT, 1, 500, 100, 1, "px", NULL},
               {"strength", "Intensidade", PX_PARAM_FLOAT, 0.1f, 4, 0.5f, 0.01f, "", NULL},
               {"gamma", "Gama", PX_PARAM_FLOAT, 0.1f, 2, 1, 0.01f, "", NULL},
               {"exposure", "Exposição", PX_PARAM_FLOAT, -5, 5, 0, 0.05f, "", NULL},
               {"detail", "Detalhe", PX_PARAM_INT, -100, 300, 30, 1, "%", NULL},
               {"vibrance", "Vibratilidade", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"saturation", "Saturação", PX_PARAM_INT, -100, 100, 20, 1, "", NULL}},
};
