/*
 * fx_mixer.c — ajustes que misturam ou trocam cores por faixa (especificacao/22):
 * Misturador de canais, Cor seletiva e Substituir cor. Todos pontuais.
 */
#include "fx_common.h"

#include <math.h>

/* ---------------------------------------------------------------------------
 * Misturador de canais: cada saída é uma soma ponderada das três entradas mais
 * uma constante. A lista Saída só escolhe qual linha aparece no diálogo.
 * ------------------------------------------------------------------------- */

enum { CM_OUTPUT, CM_ROWS, CM_MONOCHROME = CM_ROWS + 16 };

#define CM_ROW(prefix, page, r, g, b)                                                                                  \
    {prefix "_red", "Vermelho", PX_PARAM_INT, -200, 200, r, 1, "%", NULL},                            \
        {prefix "_green", "Verde", PX_PARAM_INT, -200, 200, g, 1, "%", NULL},                         \
        {prefix "_blue", "Azul", PX_PARAM_INT, -200, 200, b, 1, "%", NULL},                           \
        {prefix "_constant", "Constante", PX_PARAM_INT, -200, 200, 0, 1, "%", NULL}

#define CM_WHEN(page) "output=" #page, "output=" #page, "output=" #page, "output=" #page

static void channel_mixer(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float m[4][4]; /* linha = saída (R, G, B, cinza); colunas = R, G, B, constante */
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            m[row][col] = px_clampf(e->v[CM_ROWS + row * 4 + col], -200.0f, 200.0f) / 100.0f;
    const bool mono = e->v[CM_MONOCHROME] != 0.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float in[3] = {px_unit(s[0]), px_unit(s[1]), px_unit(s[2])};
        for (int c = 0; c < 3; ++c) {
            const float *row = m[mono ? 3 : c];
            d[c] = px_byte(row[0] * in[0] + row[1] * in[1] + row[2] * in[2] + row[3]);
        }
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_channel_mixer = {
    .id = "channel_mixer",
    .name = "Misturador de canais",
    .group = PX_FXG_ADJUST,
    .run = channel_mixer,
    .param_count = 18,
    .params = {{"output", "Saída", PX_PARAM_CHOICE, 0, 3, 0, 1, "", "Vermelho|Verde|Azul|Cinza"},
               CM_ROW("red", 0, 100, 0, 0),
               CM_ROW("green", 1, 0, 100, 0),
               CM_ROW("blue", 2, 0, 0, 100),
               CM_ROW("gray", 3, 40, 40, 20),
               {"monochrome", "Monocromático", PX_PARAM_BOOL, 0, 1, 0, 1, "", NULL}},
    .when = {NULL, CM_WHEN(0), CM_WHEN(1), CM_WHEN(2), CM_WHEN(3), NULL},
};

/* ---------------------------------------------------------------------------
 * Cor seletiva: desloca as tintas ciano, magenta, amarelo e preto só nas cores
 * de uma faixa (vermelhos, amarelos… pretos), na proporção em que o pixel
 * pertence a ela.
 * ------------------------------------------------------------------------- */

enum { SC_COLORS, SC_ADJUST, SC_METHOD = SC_ADJUST + 36 };
enum { SC_REDS, SC_YELLOWS, SC_GREENS, SC_CYANS, SC_BLUES, SC_MAGENTAS, SC_WHITES, SC_NEUTRALS, SC_BLACKS, SC_RANGES };

#define SC_RANGE(prefix, page)                                                                                         \
    {prefix "_cyan", "Ciano", PX_PARAM_INT, -100, 100, 0, 1, "%", NULL},                              \
        {prefix "_magenta", "Magenta", PX_PARAM_INT, -100, 100, 0, 1, "%", NULL},                     \
        {prefix "_yellow", "Amarelo", PX_PARAM_INT, -100, 100, 0, 1, "%", NULL},                      \
        {prefix "_black", "Preto", PX_PARAM_INT, -100, 100, 0, 1, "%", NULL}

#define SC_WHEN(page) "colors=" #page, "colors=" #page, "colors=" #page, "colors=" #page

/* Quanto o pixel pertence a cada faixa (0..1). */
static void range_weights(float r, float g, float b, float w[SC_RANGES]) {
    for (int k = 0; k < SC_RANGES; ++k) w[k] = 0.0f;
    float mx = px_maxf(r, px_maxf(g, b)), mn = px_minf(r, px_minf(g, b));
    float md = r + g + b - mx - mn;
    /* primária: o canal maior, pela distância ao do meio */
    if (r == mx && r > md) w[SC_REDS] = mx - md;
    else if (g == mx && g > md) w[SC_GREENS] = mx - md;
    else if (b == mx && b > md) w[SC_BLUES] = mx - md;
    /* secundária: os dois canais maiores, pela distância ao menor */
    if (b == mn && b < md) w[SC_YELLOWS] = md - mn;
    else if (r == mn && r < md) w[SC_CYANS] = md - mn;
    else if (g == mn && g < md) w[SC_MAGENTAS] = md - mn;
    w[SC_WHITES] = px_clamp01(2.0f * (mn - 0.5f));
    w[SC_BLACKS] = px_clamp01(2.0f * (0.5f - mx));
    w[SC_NEUTRALS] = px_clamp01(1.0f - fabsf(mx - 0.5f) - fabsf(mn - 0.5f));
}

static void selective_color(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    float adjust[SC_RANGES][4];
    bool any = false;
    for (int k = 0; k < SC_RANGES; ++k)
        for (int i = 0; i < 4; ++i) {
            adjust[k][i] = px_clampf(e->v[SC_ADJUST + k * 4 + i], -100.0f, 100.0f) / 100.0f;
            any = any || adjust[k][i] != 0.0f;
        }
    if (!any) {
        fx_copy(src, dst);
        return;
    }
    const bool relative = e->v[SC_METHOD] == 0.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float rgb[3] = {px_unit(s[0]), px_unit(s[1]), px_unit(s[2])};
        float w[SC_RANGES];
        range_weights(rgb[0], rgb[1], rgb[2], w);
        float delta[4] = {0, 0, 0, 0};
        for (int k = 0; k < SC_RANGES; ++k)
            if (w[k] > 0.0f)
                for (int c = 0; c < 4; ++c) delta[c] += w[k] * adjust[k][c];
        float key = 1.0f - px_maxf(rgb[0], px_maxf(rgb[1], rgb[2])); /* preto atual */
        float black = relative ? delta[3] * key : delta[3];
        for (int c = 0; c < 3; ++c) {
            float ink = 1.0f - rgb[c];
            ink += relative ? delta[c] * ink : delta[c];
            ink += black;
            d[c] = px_byte(1.0f - ink);
        }
        d[3] = s[3];
    }
}

const PxEffectInfo px_fx_selective_color = {
    .id = "selective_color",
    .name = "Cor seletiva",
    .group = PX_FXG_ADJUST,
    .run = selective_color,
    .param_count = 38,
    .params = {{"colors", "Cores", PX_PARAM_CHOICE, 0, 8, 0, 1, "",
                "Vermelhos|Amarelos|Verdes|Cianos|Azuis|Magentas|Brancos|Neutros|Pretos"},
               SC_RANGE("reds", 0), SC_RANGE("yellows", 1), SC_RANGE("greens", 2), SC_RANGE("cyans", 3),
               SC_RANGE("blues", 4), SC_RANGE("magentas", 5), SC_RANGE("whites", 6), SC_RANGE("neutrals", 7),
               SC_RANGE("blacks", 8),
               {"method", "Método", PX_PARAM_CHOICE, 0, 1, 0, 1, "", "Relativo|Absoluto"}},
    .when = {NULL, SC_WHEN(0), SC_WHEN(1), SC_WHEN(2), SC_WHEN(3), SC_WHEN(4), SC_WHEN(5), SC_WHEN(6), SC_WHEN(7),
             SC_WHEN(8), NULL},
};

/* ---------------------------------------------------------------------------
 * Substituir cor: Matiz/Saturação aplicado só perto de uma cor, com transição
 * linear até a tolerância.
 * ------------------------------------------------------------------------- */

enum { RC_COLOR, RC_FUZZINESS, RC_HUE, RC_SATURATION, RC_LIGHTNESS };

static void replace_color(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    const PxColor8 target = px_color_unpack(e->v[RC_COLOR]);
    const float fuzz = px_clampf(e->v[RC_FUZZINESS], 0.0f, 200.0f);
    const float dh = px_clampf(e->v[RC_HUE], -180.0f, 180.0f) / 360.0f;
    const float ds = px_clampf(e->v[RC_SATURATION], -100.0f, 100.0f) / 100.0f;
    const float dl = px_clampf(e->v[RC_LIGHTNESS], -100.0f, 100.0f) / 100.0f;
    size_t n = (size_t)src->width * (size_t)src->height;
#pragma omp parallel for schedule(static)
    for (long long i = 0; i < (long long)n; ++i) {
        const uint8_t *s = src->data + i * 4;
        uint8_t *d = dst->data + i * 4;
        float dr = (float)s[0] - target.r, dg = (float)s[1] - target.g, db = (float)s[2] - target.b;
        float distance = sqrtf((dr * dr + dg * dg + db * db) / 3.0f);
        float weight = fuzz > 0.0f ? px_clamp01(1.0f - distance / fuzz) : (distance == 0.0f ? 1.0f : 0.0f);
        d[3] = s[3];
        if (weight <= 0.0f) {
            d[0] = s[0], d[1] = s[1], d[2] = s[2];
            continue;
        }
        float rgb[3] = {px_unit(s[0]), px_unit(s[1]), px_unit(s[2])};
        float shifted[3] = {rgb[0], rgb[1], rgb[2]};
        fx_hsl_shift(shifted, dh, ds, dl);
        for (int c = 0; c < 3; ++c) d[c] = px_byte(rgb[c] + (shifted[c] - rgb[c]) * weight);
    }
}

const PxEffectInfo px_fx_replace_color = {
    .id = "replace_color",
    .name = "Substituir cor",
    .group = PX_FXG_ADJUST,
    .run = replace_color,
    .param_count = 5,
    .params = {{"color", "Cor", PX_PARAM_COLOR, 0, 16777215, 16711680, 1, "", NULL},
               {"fuzziness", "Tolerância", PX_PARAM_INT, 0, 200, 40, 1, "", NULL},
               {"hue", "Matiz", PX_PARAM_INT, -180, 180, 0, 1, "°", NULL},
               {"saturation", "Saturação", PX_PARAM_INT, -100, 100, 0, 1, "", NULL},
               {"lightness", "Luminosidade", PX_PARAM_INT, -100, 100, 0, 1, "", NULL}},
};
