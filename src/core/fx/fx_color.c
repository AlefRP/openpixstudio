/* fx_color.c — ajustes de cor: saturação, matiz, equilíbrio, preto e branco, filtros de cor. */
#include "fx_common.h"

#include <math.h>

/* ---------------------------------------------------------------------------
 * Dessaturar
 * ------------------------------------------------------------------------- */

static void desaturate(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        uint8_t y = px_byte(fx_luma(s));
        d[0] = d[1] = d[2] = y;
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_desaturate = {
    .id = "desaturate",
    .name = "Dessaturar",
    .group = PX_FXG_ADJUST,
    .run = desaturate,
    .starts_section = true,
};

/* ---------------------------------------------------------------------------
 * Vibratilidade: satura mais as cores apagadas e menos as que já são vivas.
 * ------------------------------------------------------------------------- */

enum { VB_VIBRANCE, VB_SATURATION };

static void vibrance(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float vib = px_clampf(e->v[VB_VIBRANCE], -100.0f, 100.0f) / 100.0f;
    float sat = px_clampf(e->v[VB_SATURATION], -100.0f, 100.0f) / 100.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float r = px_unit(s[0]), g = px_unit(s[1]), b = px_unit(s[2]);
        float mx = px_maxf(r, px_maxf(g, b)), mn = px_minf(r, px_minf(g, b));
        float current = mx > 1e-5f ? (mx - mn) / mx : 0.0f; /* saturação atual, 0..1 */
        float factor = (1.0f + vib * (1.0f - current)) * (1.0f + sat);
        float gray = fx_luma_f(r, g, b);
        d[0] = px_byte(gray + (r - gray) * factor);
        d[1] = px_byte(gray + (g - gray) * factor);
        d[2] = px_byte(gray + (b - gray) * factor);
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_vibrance = {
    .id = "vibrance",
    .name = "Vibratilidade",
    .group = PX_FXG_ADJUST,
    .run = vibrance,
    .starts_section = true,
    .param_count = 2,
    .params = {{"vibrance", "Vibratilidade", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"saturation", "Saturação", PX_PARAM_INT, -100, 100, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Matiz/Saturação (com a opção Colorir: todos os pixels recebem o mesmo matiz)
 * ------------------------------------------------------------------------- */

enum { HS_HUE, HS_SATURATION, HS_LIGHTNESS, HS_COLORIZE };

static void hue_saturation(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float dh = px_clampf(e->v[HS_HUE], -180.0f, 180.0f) / 360.0f;
    float ds = px_clampf(e->v[HS_SATURATION], -100.0f, 100.0f) / 100.0f;
    float dl = px_clampf(e->v[HS_LIGHTNESS], -100.0f, 100.0f) / 100.0f;
    bool colorize = e->v[HS_COLORIZE] != 0.0f;
    float fixed_hue = dh < 0.0f ? dh + 1.0f : dh;
    float fixed_sat = (ds + 1.0f) * 0.5f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float h, sat, l, rgb[3];
        fx_rgb_to_hsl(px_unit(s[0]), px_unit(s[1]), px_unit(s[2]), &h, &sat, &l);
        if (colorize) {
            h = fixed_hue;
            sat = fixed_sat;
        } else {
            h += dh;
            if (h < 0.0f) h += 1.0f;
            if (h >= 1.0f) h -= 1.0f;
            sat = ds <= 0.0f ? sat * (1.0f + ds) : sat + (1.0f - sat) * ds;
        }
        fx_hsl_to_rgb(h, px_clamp01(sat), l, &rgb[0], &rgb[1], &rgb[2]);
        for (int c = 0; c < 3; ++c) {
            float v = rgb[c];
            v = dl >= 0.0f ? v + (1.0f - v) * dl : v * (1.0f + dl);
            d[c] = px_byte(v);
        }
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_hue_saturation = {
    .id = "hue_saturation",
    .name = "Matiz/Saturação",
    .group = PX_FXG_ADJUST,
    .run = hue_saturation,
    .param_count = 4,
    .params = {{"hue", "Matiz", PX_PARAM_INT, -180, 180, 0, 1, "°", NULL},
               {"saturation", "Saturação", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"lightness", "Luminosidade", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"colorize", "Colorir", PX_PARAM_BOOL, 0, 1, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Equilíbrio de cores: desloca cada canal na faixa tonal escolhida.
 * ------------------------------------------------------------------------- */

enum { CB_CYAN_RED, CB_MAGENTA_GREEN, CB_YELLOW_BLUE, CB_RANGE, CB_PRESERVE };

static void color_balance(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float shift[3];
    shift[0] = px_clampf(e->v[CB_CYAN_RED], -100.0f, 100.0f) / 200.0f;
    shift[1] = px_clampf(e->v[CB_MAGENTA_GREEN], -100.0f, 100.0f) / 200.0f;
    shift[2] = px_clampf(e->v[CB_YELLOW_BLUE], -100.0f, 100.0f) / 200.0f;
    int range = (int)e->v[CB_RANGE]; /* 0 sombras, 1 meios-tons, 2 realces */
    bool preserve = e->v[CB_PRESERVE] != 0.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float rgb[3], out[3];
        for (int c = 0; c < 3; ++c) rgb[c] = px_unit(s[c]);
        float l = fx_luma_f(rgb[0], rgb[1], rgb[2]);
        float shadows = (1.0f - l) * (1.0f - l), highlights = l * l;
        float w = range == 0 ? shadows : (range == 2 ? highlights : 1.0f - shadows - highlights);
        for (int c = 0; c < 3; ++c) out[c] = px_clamp01(rgb[c] + shift[c] * w);
        if (preserve) { /* devolve a luminosidade que o deslocamento tirou ou pôs */
            float fix = l - fx_luma_f(out[0], out[1], out[2]);
            for (int c = 0; c < 3; ++c) out[c] += fix;
        }
        for (int c = 0; c < 3; ++c) d[c] = px_byte(out[c]);
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_color_balance = {
    .id = "color_balance",
    .name = "Equilíbrio de cores",
    .group = PX_FXG_ADJUST,
    .run = color_balance,
    .param_count = 5,
    .params = {{"cyan_red", "Ciano ↔ Vermelho", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"magenta_green", "Magenta ↔ Verde", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"yellow_blue", "Amarelo ↔ Azul", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"range", "Faixa", PX_PARAM_CHOICE, 0, 2, 1, 1, "", "Sombras|Meios-tons|Realces"},
               {"preserve", "Preservar luminosidade", PX_PARAM_BOOL, 0, 1, 1, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Preto e branco: cada família de cor (vermelhos, amarelos...) decide quão clara
 * ela fica no cinza. Com 0 % a cor vira o seu canal mais escuro; com 100 %, o mais claro.
 * ------------------------------------------------------------------------- */

enum { BW_REDS, BW_YELLOWS, BW_GREENS, BW_CYANS, BW_BLUES, BW_MAGENTAS, BW_TINT, BW_TINT_HUE };

static void black_white(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float family[6];
    for (int k = 0; k < 6; ++k) family[k] = px_clampf(e->v[k], -200.0f, 300.0f) / 100.0f;
    bool tint = e->v[BW_TINT] != 0.0f;
    float tint_hue = fmodf(px_clampf(e->v[BW_TINT_HUE], 0.0f, 360.0f), 360.0f) / 360.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float r = px_unit(s[0]), g = px_unit(s[1]), b = px_unit(s[2]);
        float mx = px_maxf(r, px_maxf(g, b)), mn = px_minf(r, px_minf(g, b));
        float gray = mx;
        if (mx - mn > 1e-5f) {
            float h, sat, l;
            fx_rgb_to_hsl(r, g, b, &h, &sat, &l);
            float pos = h * 6.0f; /* 0 vermelho, 1 amarelo, 2 verde, 3 ciano, 4 azul, 5 magenta */
            int first = (int)pos % 6, second = (first + 1) % 6;
            float t = pos - floorf(pos);
            float weight = family[first] * (1.0f - t) + family[second] * t;
            gray = mn + (mx - mn) * weight;
        }
        gray = px_clamp01(gray);
        if (tint) {
            float rgb[3];
            fx_hsl_to_rgb(tint_hue, 0.25f, gray, &rgb[0], &rgb[1], &rgb[2]);
            for (int c = 0; c < 3; ++c) d[c] = px_byte(rgb[c]);
        } else {
            d[0] = d[1] = d[2] = px_byte(gray);
        }
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_black_white = {
    .id = "black_white",
    .name = "Preto e branco",
    .group = PX_FXG_ADJUST,
    .run = black_white,
    .param_count = 8,
    .params = {{"reds", "Vermelhos", PX_PARAM_INT, -200, 300, 40, 1, "%", NULL},
               {"yellows", "Amarelos", PX_PARAM_INT, -200, 300, 60, 1, "%", NULL},
               {"greens", "Verdes", PX_PARAM_INT, -200, 300, 40, 1, "%", NULL},
               {"cyans", "Cianos", PX_PARAM_INT, -200, 300, 60, 1, "%", NULL},
               {"blues", "Azuis", PX_PARAM_INT, -200, 300, 20, 1, "%", NULL},
               {"magentas", "Magentas", PX_PARAM_INT, -200, 300, 80, 1, "%", NULL},
               {"tint", "Tonalizar", PX_PARAM_BOOL, 0, 1, 0, 1, "", NULL},
               {"tint_hue", "Matiz do tom", PX_PARAM_ANGLE, 0, 360, 35, 1, "°", NULL}},
};

/* ---------------------------------------------------------------------------
 * Filtro de fotos: como um filtro colorido na frente da lente (multiplica a cor).
 * ------------------------------------------------------------------------- */

enum { PF_COLOR, PF_DENSITY, PF_PRESERVE };

static void photo_filter(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    PxColor8 color = px_color_unpack(e->v[PF_COLOR]);
    float tint[3];
    tint[0] = px_unit(color.r);
    tint[1] = px_unit(color.g);
    tint[2] = px_unit(color.b);
    float density = px_clampf(e->v[PF_DENSITY], 0.0f, 100.0f) / 100.0f;
    bool preserve = e->v[PF_PRESERVE] != 0.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float rgb[3], out[3];
        for (int c = 0; c < 3; ++c) {
            rgb[c] = px_unit(s[c]);
            out[c] = rgb[c] * (1.0f + (tint[c] - 1.0f) * density);
        }
        if (preserve) {
            float before = fx_luma_f(rgb[0], rgb[1], rgb[2]), after = fx_luma_f(out[0], out[1], out[2]);
            if (after > 1e-5f)
                for (int c = 0; c < 3; ++c) out[c] *= before / after;
        }
        for (int c = 0; c < 3; ++c) d[c] = px_byte(out[c]);
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_photo_filter = {
    .id = "photo_filter",
    .name = "Filtro de fotos",
    .group = PX_FXG_ADJUST,
    .run = photo_filter,
    .param_count = 3,
    .params = {{"color", "Cor do filtro", PX_PARAM_COLOR, 0, 16777215, 15501824 /* #EC8A00 */, 1, "", NULL},
               {"density", "Densidade", PX_PARAM_INT, 1, 100, 25, 1, "%", NULL},
               {"preserve", "Preservar luminosidade", PX_PARAM_BOOL, 0, 1, 1, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Temperatura e matiz: esquenta (âmbar) ou esfria (azul) e corrige verde/magenta.
 * ------------------------------------------------------------------------- */

enum { TP_TEMPERATURE, TP_TINT };

static void temperature(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float t = px_clampf(e->v[TP_TEMPERATURE], -100.0f, 100.0f) / 100.0f;
    float tint = px_clampf(e->v[TP_TINT], -100.0f, 100.0f) / 100.0f;
    float gain[3];
    gain[0] = 1.0f + 0.30f * t + 0.10f * tint;
    gain[1] = 1.0f - 0.20f * tint;
    gain[2] = 1.0f - 0.30f * t + 0.10f * tint;
    uint8_t lut[3][256];
    for (int c = 0; c < 3; ++c)
        for (int v = 0; v < 256; ++v) lut[c][v] = px_byte((float)v / 255.0f * gain[c]);
    fx_apply_lut3(src, dst, lut[0], lut[1], lut[2]);
}

const PxEffectInfo px_fx_temperature = {
    .id = "temperature",
    .name = "Temperatura e matiz",
    .group = PX_FXG_ADJUST,
    .run = temperature,
    .param_count = 2,
    .params = {{"temperature", "Temperatura (frio ↔ quente)", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"tint", "Matiz (verde ↔ magenta)", PX_PARAM_INT, -100, 100, 0, 1, "", NULL}},
};

/* ---------------------------------------------------------------------------
 * Mapa de degradê: a luminosidade de cada pixel escolhe uma cor entre a cor da
 * frente (sombras) e a de fundo (realces).
 * ------------------------------------------------------------------------- */

enum { GM_REVERSE };

static void gradient_map(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    PxColor8 dark = e->fg, light = e->bg;
    if (e->v[GM_REVERSE] != 0.0f) {
        dark = e->bg;
        light = e->fg;
    }
    uint8_t ramp[256][3];
    for (int v = 0; v < 256; ++v) {
        float t = (float)v / 255.0f;
        ramp[v][0] = px_byte(px_unit(dark.r) + (px_unit(light.r) - px_unit(dark.r)) * t);
        ramp[v][1] = px_byte(px_unit(dark.g) + (px_unit(light.g) - px_unit(dark.g)) * t);
        ramp[v][2] = px_byte(px_unit(dark.b) + (px_unit(light.b) - px_unit(dark.b)) * t);
    }
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        const uint8_t *color = ramp[px_byte(fx_luma(s))];
        d[0] = color[0];
        d[1] = color[1];
        d[2] = color[2];
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_gradient_map = {
    .id = "gradient_map",
    .name = "Mapa de degradê",
    .group = PX_FXG_ADJUST,
    .run = gradient_map,
    .uses_colors = true,
    .param_count = 1,
    .params = {{"reverse", "Inverter o degradê", PX_PARAM_BOOL, 0, 1, 0, 1, "", NULL}},
};
