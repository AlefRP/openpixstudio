/*
 * fx_tone.c — ajustes de tom. Quase todos viram uma tabela de 256 entradas (LUT):
 * calcula-se a fórmula uma vez por valor possível e depois só se consulta a tabela.
 */
#include "fx_common.h"

#include <math.h>

/* ---------------------------------------------------------------------------
 * Brilho/Contraste
 * ------------------------------------------------------------------------- */

enum { BC_BRIGHTNESS, BC_CONTRAST };

static void brightness_contrast(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float c = px_clampf(e->v[BC_CONTRAST], -50.0f, 99.0f) / 100.0f;
    float k = tanf((c + 1.0f) * (float)M_PI / 4.0f); /* inclinação da reta em torno do cinza médio */
    float b = px_clampf(e->v[BC_BRIGHTNESS], -150.0f, 150.0f) / 255.0f;
    uint8_t lut[256];
    for (int v = 0; v < 256; ++v) lut[v] = px_byte(((float)v / 255.0f - 0.5f) * k + 0.5f + b);
    fx_apply_lut(src, dst, lut);
}

const PxEffectInfo px_fx_brightness_contrast = {
    .id = "brightness_contrast",
    .name = "Brilho/Contraste",
    .group = PX_FXG_ADJUST,
    .run = brightness_contrast,
    .param_count = 2,
    .params = {{"brightness", "Brilho", PX_PARAM_INT, -150, 150, 0, 1, "", NULL},
               {"contrast", "Contraste", PX_PARAM_INT, -50, 100, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Níveis
 * ------------------------------------------------------------------------- */

enum { LV_CHANNEL, LV_IN_BLACK, LV_GAMMA, LV_IN_WHITE, LV_OUT_BLACK, LV_OUT_WHITE };

static void levels(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float ib = px_clampf(e->v[LV_IN_BLACK], 0.0f, 253.0f);
    float iw = px_clampf(e->v[LV_IN_WHITE], ib + 1.0f, 255.0f);
    float g = px_clampf(e->v[LV_GAMMA], 0.1f, 9.99f);
    float ob = px_clampf(e->v[LV_OUT_BLACK], 0.0f, 255.0f) / 255.0f;
    float ow = px_clampf(e->v[LV_OUT_WHITE], 0.0f, 255.0f) / 255.0f;
    uint8_t lut[256], same[256];
    for (int v = 0; v < 256; ++v) {
        float t = px_clamp01(((float)v - ib) / (iw - ib)); /* entrada: estica entre preto e branco */
        t = powf(t, 1.0f / g);                             /* gama: move os meios-tons */
        lut[v] = px_byte(ob + t * (ow - ob));              /* saída: comprime na faixa pedida */
    }
    fx_lut_identity(same);
    switch ((int)e->v[LV_CHANNEL]) {
    case 1: fx_apply_lut3(src, dst, lut, same, same); break;
    case 2: fx_apply_lut3(src, dst, same, lut, same); break;
    case 3: fx_apply_lut3(src, dst, same, same, lut); break;
    default: fx_apply_lut(src, dst, lut); break;
    }
}

const PxEffectInfo px_fx_levels = {
    .id = "levels",
    .name = "Níveis",
    .group = PX_FXG_ADJUST,
    .run = levels,
    .param_count = 6,
    .params = {{"channel", "Canal", PX_PARAM_CHOICE, 0, 3, 0, 1, "", "RGB|Vermelho|Verde|Azul"},
               {"in_black", "Entrada: preto", PX_PARAM_INT, 0, 253, 0, 1, "", NULL},
               {"gamma", "Gama (meios-tons)", PX_PARAM_FLOAT, 0.1f, 9.99f, 1, 0.01f, "", NULL},
               {"in_white", "Entrada: branco", PX_PARAM_INT, 2, 255, 255, 1, "", NULL},
               {"out_black", "Saída: preto", PX_PARAM_INT, 0, 255, 0, 1, "", NULL},
               {"out_white", "Saída: branco", PX_PARAM_INT, 0, 255, 255, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Curvas: a curva de cada canal é aplicada primeiro; depois, a curva geral (RGB).
 * ------------------------------------------------------------------------- */

static void curves(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    uint8_t all[256], channel[3][256], out[3][256];
    px_curve_lut(&e->curve[0], all);
    for (int c = 0; c < 3; ++c) {
        px_curve_lut(&e->curve[c + 1], channel[c]);
        for (int v = 0; v < 256; ++v) out[c][v] = all[channel[c][v]];
    }
    fx_apply_lut3(src, dst, out[0], out[1], out[2]);
}

const PxEffectInfo px_fx_curves = {
    .id = "curves",
    .name = "Curvas",
    .group = PX_FXG_ADJUST,
    .run = curves,
    .uses_curves = true,
    .param_count = 0,
};

/* ---------------------------------------------------------------------------
 * Exposição: trabalha em luz linear (aproximação: potência 2,2), onde dobrar a
 * exposição é multiplicar por 2 — como abrir um ponto de diafragma.
 * ------------------------------------------------------------------------- */

enum { EX_EXPOSURE, EX_OFFSET, EX_GAMMA };

static void exposure(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float gain = powf(2.0f, px_clampf(e->v[EX_EXPOSURE], -10.0f, 10.0f));
    float offset = px_clampf(e->v[EX_OFFSET], -0.5f, 0.5f);
    float gamma = px_clampf(e->v[EX_GAMMA], 0.1f, 9.99f);
    uint8_t lut[256];
    for (int v = 0; v < 256; ++v) {
        float linear = powf((float)v / 255.0f, 2.2f);
        linear = px_clamp01(linear * gain + offset);
        lut[v] = px_byte(powf(powf(linear, 1.0f / 2.2f), 1.0f / gamma));
    }
    fx_apply_lut(src, dst, lut);
}

const PxEffectInfo px_fx_exposure = {
    .id = "exposure",
    .name = "Exposição",
    .group = PX_FXG_ADJUST,
    .run = exposure,
    .param_count = 3,
    .params = {{"exposure", "Exposição", PX_PARAM_FLOAT, -5, 5, 0, 0.01f, "pontos", NULL},
               {"offset", "Deslocamento", PX_PARAM_FLOAT, -0.5f, 0.5f, 0, 0.001f, "", NULL},
               {"gamma", "Correção de gama", PX_PARAM_FLOAT, 0.1f, 9.99f, 1, 0.01f, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Inverter, Posterizar, Solarizar, Limiar
 * ------------------------------------------------------------------------- */

static void invert(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    uint8_t lut[256];
    for (int v = 0; v < 256; ++v) lut[v] = (uint8_t)(255 - v);
    fx_apply_lut(src, dst, lut);
}

const PxEffectInfo px_fx_invert = {
    .id = "invert",
    .name = "Inverter",
    .group = PX_FXG_ADJUST,
    .run = invert,
    .starts_section = true,
};

enum { PO_LEVELS };

static void posterize(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float n = px_clampf(e->v[PO_LEVELS], 2.0f, 255.0f);
    uint8_t lut[256];
    for (int v = 0; v < 256; ++v) lut[v] = px_byte(roundf((float)v / 255.0f * (n - 1.0f)) / (n - 1.0f));
    fx_apply_lut(src, dst, lut);
}

const PxEffectInfo px_fx_posterize = {
    .id = "posterize",
    .name = "Posterizar",
    .group = PX_FXG_ADJUST,
    .run = posterize,
    .param_count = 1,
    .params = {{"levels", "Níveis", PX_PARAM_INT, 2, 255, 4, 1, "", NULL}},
};

/* Solarizar: a metade clara da escala é invertida, como num filme superexposto. */
static void solarize(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    uint8_t lut[256];
    for (int v = 0; v < 256; ++v) lut[v] = (uint8_t)(v < 128 ? v : 255 - v);
    fx_apply_lut(src, dst, lut);
}

const PxEffectInfo px_fx_solarize = {
    .id = "solarize",
    .name = "Solarizar",
    .group = PX_FXG_STYLIZE,
    .run = solarize,
};

enum { TH_LEVEL };

static void threshold(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float t = px_clampf(e->v[TH_LEVEL], 1.0f, 255.0f) / 255.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        uint8_t v = fx_luma(s) >= t ? 255 : 0;
        d[0] = d[1] = d[2] = v;
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_threshold = {
    .id = "threshold",
    .name = "Limiar",
    .group = PX_FXG_ADJUST,
    .run = threshold,
    .param_count = 1,
    .params = {{"level", "Nível", PX_PARAM_INT, 1, 255, 128, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Equalizar: redistribui a luminosidade para ocupar toda a escala por igual.
 * ------------------------------------------------------------------------- */

static void equalize(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    size_t n = (size_t)src->width * (size_t)src->height;
    uint64_t hist[256];
    uint64_t total = fx_luma_histogram(src, hist);
    float map[256];
    uint64_t cdf = 0, cdf_min = 0;
    for (int v = 0; v < 256; ++v)
        if (hist[v]) {
            cdf_min = hist[v];
            break;
        }
    for (int v = 0; v < 256; ++v) {
        cdf += hist[v];
        map[v] = total > cdf_min ? (float)(cdf - cdf_min) / (float)(total - cdf_min) : (float)v / 255.0f;
        map[v] = px_clamp01(map[v]);
    }
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float l = fx_luma(s);
        float target = map[px_byte(l)];
        for (int c = 0; c < 3; ++c) d[c] = l > 1e-4f ? px_byte(px_unit(s[c]) * target / l) : px_byte(target);
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_equalize = {
    .id = "equalize",
    .name = "Equalizar",
    .group = PX_FXG_ADJUST,
    .run = equalize,
};

/* ---------------------------------------------------------------------------
 * Tons e contraste automáticos: esticam a escala entre o ponto mais escuro e o
 * mais claro, desprezando 0,1 % dos pixels de cada ponta (pontos isolados).
 * ------------------------------------------------------------------------- */

static void clipped_range(const uint64_t hist[256], uint64_t total, int *lo, int *hi) {
    uint64_t clip = total / 1000, acc = 0;
    *lo = 0;
    *hi = 255;
    for (int v = 0; v < 256; ++v) {
        acc += hist[v];
        if (acc > clip) {
            *lo = v;
            break;
        }
    }
    acc = 0;
    for (int v = 255; v >= 0; --v) {
        acc += hist[v];
        if (acc > clip) {
            *hi = v;
            break;
        }
    }
}

static void stretch_lut(int lo, int hi, uint8_t lut[256]) {
    if (hi <= lo) {
        fx_lut_identity(lut);
        return;
    }
    for (int v = 0; v < 256; ++v) lut[v] = px_byte((float)(v - lo) / (float)(hi - lo));
}

/* Contraste automático: a mesma tabela nos três canais (não muda o equilíbrio de cores). */
static void auto_contrast(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    uint64_t hist[256];
    uint64_t total = fx_luma_histogram(src, hist);
    int lo, hi;
    clipped_range(hist, total, &lo, &hi);
    uint8_t lut[256];
    stretch_lut(lo, hi, lut);
    fx_apply_lut(src, dst, lut);
}

const PxEffectInfo px_fx_auto_contrast = {
    .id = "auto_contrast",
    .name = "Contraste automático",
    .group = PX_FXG_ADJUST,
    .run = auto_contrast,
};

/* Tons automáticos: uma tabela por canal (também corrige dominantes de cor). */
static void auto_tone(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    uint64_t hist[3][256] = {{0}};
    uint64_t total = 0;
    size_t n = (size_t)src->width * (size_t)src->height;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *s = src->data + i * 4;
        if (s[3] == 0) continue;
        hist[0][s[0]]++;
        hist[1][s[1]]++;
        hist[2][s[2]]++;
        total++;
    }
    uint8_t lut[3][256];
    for (int c = 0; c < 3; ++c) {
        int lo, hi;
        clipped_range(hist[c], total, &lo, &hi);
        stretch_lut(lo, hi, lut[c]);
    }
    fx_apply_lut3(src, dst, lut[0], lut[1], lut[2]);
}

const PxEffectInfo px_fx_auto_tone = {
    .id = "auto_tone",
    .name = "Tons automáticos",
    .group = PX_FXG_ADJUST,
    .run = auto_tone,
    .starts_section = true,
};

/* ---------------------------------------------------------------------------
 * Cor automática (especificacao/22): Tons automáticos por canal e, depois, um
 * gama por canal que leva a média dos pixels quase neutros ao cinza.
 * ------------------------------------------------------------------------- */

static void auto_color(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    uint64_t hist[3][256] = {{0}};
    uint64_t total = 0;
    size_t n = (size_t)src->width * (size_t)src->height;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *s = src->data + i * 4;
        if (s[3] == 0) continue;
        hist[0][s[0]]++;
        hist[1][s[1]]++;
        hist[2][s[2]]++;
        total++;
    }
    uint8_t lut[3][256];
    for (int c = 0; c < 3; ++c) {
        int lo, hi;
        clipped_range(hist[c], total, &lo, &hi);
        stretch_lut(lo, hi, lut[c]);
    }
    /* média dos quase neutros depois de esticar */
    double sum[3] = {0, 0, 0};
    uint64_t count = 0;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *s = src->data + i * 4;
        if (s[3] == 0) continue;
        float v[3] = {px_unit(lut[0][s[0]]), px_unit(lut[1][s[1]]), px_unit(lut[2][s[2]])};
        float mx = px_maxf(v[0], px_maxf(v[1], v[2])), mn = px_minf(v[0], px_minf(v[1], v[2]));
        float luma = fx_luma_f(v[0], v[1], v[2]);
        if (mx <= 0.0f || (mx - mn) / mx >= 0.2f || luma < 0.2f || luma > 0.8f) continue;
        for (int c = 0; c < 3; ++c) sum[c] += v[c];
        count++;
    }
    if (count) {
        double mean[3], gray = 0.0;
        for (int c = 0; c < 3; ++c) gray += (mean[c] = sum[c] / (double)count) / 3.0;
        for (int c = 0; c < 3; ++c) {
            if (mean[c] <= 0.01 || mean[c] >= 0.99) continue;
            double gamma = log(gray) / log(mean[c]);
            gamma = gamma < 0.5 ? 0.5 : (gamma > 2.0 ? 2.0 : gamma);
            for (int v = 0; v < 256; ++v) lut[c][v] = px_byte((float)pow(px_unit(lut[c][v]), gamma));
        }
    }
    fx_apply_lut3(src, dst, lut[0], lut[1], lut[2]);
}

const PxEffectInfo px_fx_auto_color = {
    .id = "auto_color",
    .name = "Cor automática",
    .group = PX_FXG_ADJUST,
    .run = auto_color,
};
