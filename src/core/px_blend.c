#include "px_blend.h"

#include <math.h>
#include <string.h>

typedef struct BlendInfo {
    const char *name;
    const char *id;
} BlendInfo;

/* A ordem segue o enum PxBlendMode. */
static const BlendInfo k_blend_info[PX_BLEND_COUNT] = {
    {"Normal", "normal"},
    {"Dissolver", "dissolve"},
    {"Escurecer", "darken"},
    {"Multiplicar", "multiply"},
    {"Queimar cor", "color-burn"},
    {"Queimar linear", "linear-burn"},
    {"Cor mais escura", "darker-color"},
    {"Clarear", "lighten"},
    {"Tela", "screen"},
    {"Esquivar cor", "color-dodge"},
    {"Esquivar linear (somar)", "linear-dodge"},
    {"Cor mais clara", "lighter-color"},
    {"Sobrepor", "overlay"},
    {"Luz suave", "soft-light"},
    {"Luz forte", "hard-light"},
    {"Luz intensa", "vivid-light"},
    {"Luz linear", "linear-light"},
    {"Luz pontual", "pin-light"},
    {"Mistura rígida", "hard-mix"},
    {"Diferença", "difference"},
    {"Exclusão", "exclusion"},
    {"Subtrair", "subtract"},
    {"Dividir", "divide"},
    {"Matiz", "hue"},
    {"Saturação", "saturation"},
    {"Cor", "color"},
    {"Luminosidade", "luminosity"},
};

const char *px_blend_name(PxBlendMode mode) {
    return (unsigned)mode < PX_BLEND_COUNT ? k_blend_info[mode].name : "?";
}

const char *px_blend_id(PxBlendMode mode) {
    return (unsigned)mode < PX_BLEND_COUNT ? k_blend_info[mode].id : "normal";
}

PxBlendMode px_blend_from_id(const char *id) {
    for (int i = 0; i < PX_BLEND_COUNT; ++i)
        if (strcmp(k_blend_info[i].id, id) == 0) return (PxBlendMode)i;
    return PX_BLEND_NORMAL;
}

/* ---------------------------------------------------------------------------
 * Modos separáveis: uma função por canal
 * ------------------------------------------------------------------------- */

static float multiply(float b, float s) { return b * s; }
static float screen(float b, float s) { return b + s - b * s; }

static float color_burn(float b, float s) {
    if (b >= 1.0f) return 1.0f;
    if (s <= 0.0f) return 0.0f;
    return 1.0f - px_minf(1.0f, (1.0f - b) / s);
}

static float color_dodge(float b, float s) {
    if (b <= 0.0f) return 0.0f;
    if (s >= 1.0f) return 1.0f;
    return px_minf(1.0f, b / (1.0f - s));
}

static float hard_light(float b, float s) {
    return s <= 0.5f ? multiply(b, 2.0f * s) : screen(b, 2.0f * s - 1.0f);
}

static float soft_light(float b, float s) {
    if (s <= 0.5f) return b - (1.0f - 2.0f * s) * b * (1.0f - b);
    float d = b <= 0.25f ? ((16.0f * b - 12.0f) * b + 4.0f) * b : sqrtf(b);
    return b + (2.0f * s - 1.0f) * (d - b);
}

static float blend_channel(PxBlendMode mode, float b, float s) {
    switch (mode) {
    case PX_BLEND_DARKEN: return px_minf(b, s);
    case PX_BLEND_MULTIPLY: return multiply(b, s);
    case PX_BLEND_COLOR_BURN: return color_burn(b, s);
    case PX_BLEND_LINEAR_BURN: return px_maxf(0.0f, b + s - 1.0f);
    case PX_BLEND_LIGHTEN: return px_maxf(b, s);
    case PX_BLEND_SCREEN: return screen(b, s);
    case PX_BLEND_COLOR_DODGE: return color_dodge(b, s);
    case PX_BLEND_LINEAR_DODGE: return px_minf(1.0f, b + s);
    case PX_BLEND_OVERLAY: return hard_light(s, b); /* luz forte com os papéis trocados */
    case PX_BLEND_SOFT_LIGHT: return soft_light(b, s);
    case PX_BLEND_HARD_LIGHT: return hard_light(b, s);
    case PX_BLEND_VIVID_LIGHT:
        return s <= 0.5f ? color_burn(b, 2.0f * s) : color_dodge(b, 2.0f * (s - 0.5f));
    case PX_BLEND_LINEAR_LIGHT: return px_clamp01(b + 2.0f * s - 1.0f);
    case PX_BLEND_PIN_LIGHT: return s <= 0.5f ? px_minf(b, 2.0f * s) : px_maxf(b, 2.0f * s - 1.0f);
    case PX_BLEND_HARD_MIX: return (b + s >= 1.0f) ? 1.0f : 0.0f;
    case PX_BLEND_DIFFERENCE: return fabsf(b - s);
    case PX_BLEND_EXCLUSION: return b + s - 2.0f * b * s;
    case PX_BLEND_SUBTRACT: return px_maxf(0.0f, b - s);
    case PX_BLEND_DIVIDE:
        if (s <= 0.0f) return b > 0.0f ? 1.0f : 0.0f;
        return px_minf(1.0f, b / s);
    default: return s; /* Normal */
    }
}

/* ---------------------------------------------------------------------------
 * Modos não separáveis (W3C): Lum, ClipColor, SetLum, Sat, SetSat
 * ------------------------------------------------------------------------- */

static float lum(const float c[3]) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }

static void clip_color(float c[3]) {
    float l = lum(c);
    float n = px_minf(c[0], px_minf(c[1], c[2]));
    float x = px_maxf(c[0], px_maxf(c[1], c[2]));
    if (n < 0.0f && l - n > 1e-6f)
        for (int i = 0; i < 3; ++i) c[i] = l + (c[i] - l) * l / (l - n);
    if (x > 1.0f && x - l > 1e-6f)
        for (int i = 0; i < 3; ++i) c[i] = l + (c[i] - l) * (1.0f - l) / (x - l);
}

static void set_lum(const float c[3], float l, float out[3]) {
    float d = l - lum(c);
    for (int i = 0; i < 3; ++i) out[i] = c[i] + d;
    clip_color(out);
}

static float sat(const float c[3]) {
    return px_maxf(c[0], px_maxf(c[1], c[2])) - px_minf(c[0], px_minf(c[1], c[2]));
}

static void set_sat(const float c[3], float s, float out[3]) {
    /* ordena os índices: lo <= mid <= hi */
    int lo = 0, mid = 1, hi = 2, t;
    if (c[lo] > c[mid]) { t = lo; lo = mid; mid = t; }
    if (c[mid] > c[hi]) { t = mid; mid = hi; hi = t; }
    if (c[lo] > c[mid]) { t = lo; lo = mid; mid = t; }
    if (c[hi] > c[lo]) {
        out[mid] = (c[mid] - c[lo]) * s / (c[hi] - c[lo]);
        out[hi] = s;
    } else {
        out[mid] = out[hi] = 0.0f;
    }
    out[lo] = 0.0f;
}

void px_blend_rgb(PxBlendMode mode, const float cb[3], const float cs[3], float out[3]) {
    float tmp[3];
    switch (mode) {
    case PX_BLEND_DARKER_COLOR:
    case PX_BLEND_LIGHTER_COLOR: {
        float sb = cb[0] + cb[1] + cb[2], ss = cs[0] + cs[1] + cs[2];
        bool pick_src = (mode == PX_BLEND_DARKER_COLOR) ? (ss < sb) : (ss > sb);
        memcpy(out, pick_src ? cs : cb, 3 * sizeof(float));
        return;
    }
    case PX_BLEND_HUE:
        set_sat(cs, sat(cb), tmp);
        set_lum(tmp, lum(cb), out);
        return;
    case PX_BLEND_SATURATION:
        set_sat(cb, sat(cs), tmp);
        set_lum(tmp, lum(cb), out);
        return;
    case PX_BLEND_COLOR:
        set_lum(cs, lum(cb), out);
        return;
    case PX_BLEND_LUMINOSITY:
        set_lum(cb, lum(cs), out);
        return;
    default:
        for (int i = 0; i < 3; ++i) out[i] = blend_channel(mode, cb[i], cs[i]);
        return;
    }
}

void px_blend_over(PxBlendMode mode, float dst[4], const float src[4]) {
    float as = src[3];
    if (as <= 0.0f) return;
    float ab = dst[3];

    float mixed[3];
    if (mode == PX_BLEND_NORMAL || mode == PX_BLEND_DISSOLVE || ab <= 0.0f) {
        memcpy(mixed, src, sizeof mixed);
    } else {
        px_blend_rgb(mode, dst, src, mixed);
        /* onde o fundo é transparente vale a cor pura da camada */
        for (int i = 0; i < 3; ++i) mixed[i] = (1.0f - ab) * src[i] + ab * mixed[i];
    }

    float ao = as + ab * (1.0f - as);
    if (ao <= 0.0f) {
        dst[0] = dst[1] = dst[2] = dst[3] = 0.0f;
        return;
    }
    float kb = (1.0f - as) * ab;
    for (int i = 0; i < 3; ++i) dst[i] = (as * mixed[i] + kb * dst[i]) / ao;
    dst[3] = ao;
}
