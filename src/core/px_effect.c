/* px_effect.c — registro dos efeitos, valores e aplicação à camada. */
#include "px_effect.h"
#include "core/px_gpu.h"

#include "fx/fx_common.h"

#include <math.h>
#include <string.h>

/* A ordem dos menus é a ordem de PxEffectKind. */
static const PxEffectInfo *const k_effects[PX_FX_COUNT] = {
    [PX_FX_BRIGHTNESS_CONTRAST] = &px_fx_brightness_contrast,
    [PX_FX_LEVELS] = &px_fx_levels,
    [PX_FX_CURVES] = &px_fx_curves,
    [PX_FX_EXPOSURE] = &px_fx_exposure,
    [PX_FX_VIBRANCE] = &px_fx_vibrance,
    [PX_FX_HUE_SATURATION] = &px_fx_hue_saturation,
    [PX_FX_COLOR_BALANCE] = &px_fx_color_balance,
    [PX_FX_BLACK_WHITE] = &px_fx_black_white,
    [PX_FX_PHOTO_FILTER] = &px_fx_photo_filter,
    [PX_FX_TEMPERATURE] = &px_fx_temperature,
    [PX_FX_CHANNEL_MIXER] = &px_fx_channel_mixer,
    [PX_FX_SELECTIVE_COLOR] = &px_fx_selective_color,
    [PX_FX_INVERT] = &px_fx_invert,
    [PX_FX_POSTERIZE] = &px_fx_posterize,
    [PX_FX_THRESHOLD] = &px_fx_threshold,
    [PX_FX_GRADIENT_MAP] = &px_fx_gradient_map,
    [PX_FX_DESATURATE] = &px_fx_desaturate,
    [PX_FX_REPLACE_COLOR] = &px_fx_replace_color,
    [PX_FX_SHADOWS_HIGHLIGHTS] = &px_fx_shadows_highlights,
    [PX_FX_HDR_TONING] = &px_fx_hdr_toning,
    [PX_FX_EQUALIZE] = &px_fx_equalize,
    [PX_FX_AUTO_TONE] = &px_fx_auto_tone,
    [PX_FX_AUTO_CONTRAST] = &px_fx_auto_contrast,
    [PX_FX_AUTO_COLOR] = &px_fx_auto_color,
    [PX_FX_GAUSSIAN_BLUR] = &px_fx_gaussian_blur,
    [PX_FX_BOX_BLUR] = &px_fx_box_blur,
    [PX_FX_MOTION_BLUR] = &px_fx_motion_blur,
    [PX_FX_SHARPEN] = &px_fx_sharpen,
    [PX_FX_UNSHARP_MASK] = &px_fx_unsharp_mask,
    [PX_FX_ADD_NOISE] = &px_fx_add_noise,
    [PX_FX_MEDIAN] = &px_fx_median,
    [PX_FX_PIXELATE] = &px_fx_pixelate,
    [PX_FX_FIND_EDGES] = &px_fx_find_edges,
    [PX_FX_EMBOSS] = &px_fx_emboss,
    [PX_FX_GLOW] = &px_fx_glow,
    [PX_FX_OIL_PAINT] = &px_fx_oil_paint,
    [PX_FX_SOLARIZE] = &px_fx_solarize,
    [PX_FX_VIGNETTE] = &px_fx_vignette,
    [PX_FX_TWIRL] = &px_fx_twirl,
    [PX_FX_PINCH] = &px_fx_pinch,
    [PX_FX_WAVE] = &px_fx_wave,
    [PX_FX_CLOUDS] = &px_fx_clouds,
    [PX_FX_HIGH_PASS] = &px_fx_high_pass,
    [PX_FX_OFFSET] = &px_fx_offset,
    [PX_FX_MINIMUM] = &px_fx_minimum,
    [PX_FX_MAXIMUM] = &px_fx_maximum,
    [PX_FX_AVERAGE] = &px_fx_average,
    [PX_FX_RADIAL_BLUR] = &px_fx_radial_blur,
    [PX_FX_SURFACE_BLUR] = &px_fx_surface_blur,
    [PX_FX_SMART_BLUR] = &px_fx_smart_blur,
    [PX_FX_LENS_BLUR] = &px_fx_lens_blur,
    [PX_FX_TILT_SHIFT] = &px_fx_tilt_shift,
    [PX_FX_IRIS_BLUR] = &px_fx_iris_blur,
    [PX_FX_SMART_SHARPEN] = &px_fx_smart_sharpen,
    [PX_FX_REDUCE_NOISE] = &px_fx_reduce_noise,
    [PX_FX_DUST_SCRATCHES] = &px_fx_dust_scratches,
    [PX_FX_DESPECKLE] = &px_fx_despeckle,
    [PX_FX_COLOR_HALFTONE] = &px_fx_color_halftone,
    [PX_FX_CRYSTALLIZE] = &px_fx_crystallize,
    [PX_FX_FACET] = &px_fx_facet,
    [PX_FX_FRAGMENT] = &px_fx_fragment,
    [PX_FX_MEZZOTINT] = &px_fx_mezzotint,
    [PX_FX_POINTILLIZE] = &px_fx_pointillize,
    [PX_FX_POLAR_COORDINATES] = &px_fx_polar_coordinates,
    [PX_FX_RIPPLE] = &px_fx_ripple,
    [PX_FX_SHEAR] = &px_fx_shear,
    [PX_FX_SPHERIZE] = &px_fx_spherize,
    [PX_FX_ZIGZAG] = &px_fx_zigzag,
    [PX_FX_DIFFERENCE_CLOUDS] = &px_fx_difference_clouds,
    [PX_FX_FIBERS] = &px_fx_fibers,
    [PX_FX_LENS_FLARE] = &px_fx_lens_flare,
    [PX_FX_LIGHTING] = &px_fx_lighting,
    [PX_FX_DIFFUSE] = &px_fx_diffuse,
    [PX_FX_EXTRUDE] = &px_fx_extrude,
    [PX_FX_TILES] = &px_fx_tiles,
    [PX_FX_TRACE_CONTOUR] = &px_fx_trace_contour,
    [PX_FX_WIND] = &px_fx_wind,
    [PX_FX_HSB_HSL] = &px_fx_hsb_hsl,
    [PX_FX_CUSTOM] = &px_fx_custom,
    [PX_FX_NTSC_COLORS] = &px_fx_ntsc_colors,
    [PX_FX_DEINTERLACE] = &px_fx_deinterlace,
};

/* ---------------------------------------------------------------------------
 * Registro
 * ------------------------------------------------------------------------- */

const PxEffectInfo *px_effect_info(PxEffectKind kind) {
    return (unsigned)kind < PX_FX_COUNT ? k_effects[kind] : NULL;
}

PxEffectKind px_effect_from_id(const char *id) {
    if (id)
        for (int k = 0; k < PX_FX_COUNT; ++k)
            if (strcmp(k_effects[k]->id, id) == 0) return (PxEffectKind)k;
    return PX_FX_COUNT;
}

const char *px_effect_name(PxEffectKind kind) {
    const PxEffectInfo *info = px_effect_info(kind);
    return info ? info->name : "?";
}

const char *px_effect_group_name(PxEffectGroup group) {
    static const char *names[PX_FXG_COUNT] = {
        "Ajustes", "Desfoque", "Nitidez", "Ruído", "Pixelização", "Estilização", "Distorção", "Renderização", "Outros",
        "Vídeo",
    };
    return (unsigned)group < PX_FXG_COUNT ? names[group] : "?";
}

bool px_effect_has_params(PxEffectKind kind) {
    const PxEffectInfo *info = px_effect_info(kind);
    return info && (info->param_count > 0 || info->uses_curves);
}

/* ---------------------------------------------------------------------------
 * Valores
 * ------------------------------------------------------------------------- */

void px_effect_init(PxEffect *e, PxEffectKind kind) {
    memset(e, 0, sizeof *e);
    e->kind = kind;
    e->seed = 1;
    e->fg = px_rgba(0, 0, 0, 255);
    e->bg = px_rgba(255, 255, 255, 255);
    for (int c = 0; c < PX_CURVE_CHANNELS; ++c) px_curve_reset(&e->curve[c]);
    const PxEffectInfo *info = px_effect_info(kind);
    if (!info) return;
    for (int i = 0; i < info->param_count; ++i) e->v[i] = info->params[i].def;
}

int px_effect_param_index(PxEffectKind kind, const char *param_id) {
    const PxEffectInfo *info = px_effect_info(kind);
    if (!info || !param_id) return -1;
    for (int i = 0; i < info->param_count; ++i)
        if (strcmp(info->params[i].id, param_id) == 0) return i;
    return -1;
}

bool px_effect_set(PxEffect *e, const char *param_id, float value) {
    int i = px_effect_param_index(e->kind, param_id);
    if (i < 0) return false;
    e->v[i] = px_param_clamp(&px_effect_info(e->kind)->params[i], value);
    return true;
}

float px_effect_get(const PxEffect *e, const char *param_id) {
    int i = px_effect_param_index(e->kind, param_id);
    return i < 0 ? 0.0f : e->v[i];
}

static bool curve_equal(const PxCurve *a, const PxCurve *b) {
    if (a->count != b->count) return false;
    for (int i = 0; i < a->count; ++i)
        if (a->x[i] != b->x[i] || a->y[i] != b->y[i]) return false;
    return true;
}

/* Campo a campo: comparar a memória da struct inteira incluiria bytes de preenchimento. */
bool px_effect_equal(const PxEffect *a, const PxEffect *b) {
    if (a->kind != b->kind || a->seed != b->seed) return false;
    if (memcmp(&a->fg, &b->fg, sizeof a->fg) != 0 || memcmp(&a->bg, &b->bg, sizeof a->bg) != 0) return false;
    for (int i = 0; i < PX_FX_MAX_PARAMS; ++i)
        if (a->v[i] != b->v[i]) return false;
    for (int c = 0; c < PX_CURVE_CHANNELS; ++c)
        if (!curve_equal(&a->curve[c], &b->curve[c])) return false;
    return true;
}

/* ---------------------------------------------------------------------------
 * Alcance espacial
 * -------------------------------------------------------------------------
 */

/*
 * Raio do desfoque gaussiano de px_blur_gaussian (px_blur.c): até ceil(3 * sigma)
 * na convolução exata; na aproximação por três caixas a soma dos raios fica abaixo
 * de 3 * sigma + 3. A margem extra mantém o compositor sempre no lado seguro:
 * halo a mais custa um pouco, halo a menos muda o resultado.
 */
static int gaussian_reach(float sigma) {
    if (!(sigma > 0.0f) || sigma < 0.1f) return 0; /* px_blur_gaussian não faz nada */
    return (int)ceilf(3.0f * sigma) + 8;
}

/* Raio de um parâmetro inteiro "radius", com teto generoso (só superestimar). */
static int radius_reach(const PxEffect *e, const char *id, int cap) {
    float r = px_effect_get(e, id);
    if (!(r > 0.0f)) return 0;
    int n = (int)lroundf(r) + 2;
    return n > cap ? cap : n;
}

int px_effect_reach(const PxEffect *e) {
    if (!e) return -1;
    switch (e->kind) {
        /* ajustes de cor: pontuais, cada pixel só depende de si mesmo */
        case PX_FX_BRIGHTNESS_CONTRAST:
        case PX_FX_LEVELS:
        case PX_FX_CURVES:
        case PX_FX_EXPOSURE:
        case PX_FX_VIBRANCE:
        case PX_FX_HUE_SATURATION:
        case PX_FX_COLOR_BALANCE:
        case PX_FX_BLACK_WHITE:
        case PX_FX_PHOTO_FILTER:
        case PX_FX_TEMPERATURE:
        case PX_FX_INVERT:
        case PX_FX_POSTERIZE:
        case PX_FX_THRESHOLD:
        case PX_FX_GRADIENT_MAP:
        case PX_FX_DESATURATE:
        case PX_FX_CHANNEL_MIXER:
        case PX_FX_SELECTIVE_COLOR:
        case PX_FX_REPLACE_COLOR:
        case PX_FX_HSB_HSL:
        case PX_FX_NTSC_COLORS:
            return 0;
        /* vizinhança finita: o halo precisa cobrir o kernel */
        case PX_FX_GAUSSIAN_BLUR:
        case PX_FX_UNSHARP_MASK:
        case PX_FX_HIGH_PASS:
        case PX_FX_GLOW:
            return gaussian_reach(px_effect_get(e, "radius"));
        case PX_FX_BOX_BLUR:
            return radius_reach(e, "radius", 512);
        case PX_FX_MOTION_BLUR: {
            float distance = px_clampf(px_effect_get(e, "distance"), 1.0f, 999.0f);
            return (int)lroundf(distance) / 2 + 3;
        }
        case PX_FX_MEDIAN:
            return radius_reach(e, "radius", 32);
        case PX_FX_MINIMUM:
        case PX_FX_MAXIMUM:
            return radius_reach(e, "radius", 128);
        case PX_FX_OIL_PAINT:
            return radius_reach(e, "radius", 16);
        case PX_FX_SHARPEN:
        case PX_FX_FIND_EDGES:
            return 2;
        case PX_FX_EMBOSS: {
            float h = px_clampf(px_effect_get(e, "height"), 1.0f, 10.0f);
            return (int)lroundf(h) + 2;
        }
        /* leva 4 (especificacao/22): desfoques locais da luma ou da imagem */
        case PX_FX_SHADOWS_HIGHLIGHTS:
            return px_maxi(gaussian_reach(px_effect_get(e, "shadow_radius")),
                           gaussian_reach(px_effect_get(e, "highlight_radius")));
        case PX_FX_HDR_TONING:
            return gaussian_reach(px_effect_get(e, "radius"));
        case PX_FX_SMART_SHARPEN:
            return gaussian_reach(px_maxf(px_effect_get(e, "radius"), 1.0f));
        case PX_FX_SURFACE_BLUR:
        case PX_FX_SMART_BLUR:
            return radius_reach(e, "radius", 128);
        case PX_FX_LENS_BLUR:
            return radius_reach(e, "radius", 128) + 1;
        case PX_FX_DUST_SCRATCHES:
            return radius_reach(e, "radius", 64);
        case PX_FX_REDUCE_NOISE: /* superfície raio 2, crominância e nitidez raio 1 */
            return 4 + gaussian_reach(px_effect_get(e, "color_noise") / 20.0f) + gaussian_reach(1.0f);
        case PX_FX_DESPECKLE:
        case PX_FX_FACET:
        case PX_FX_CUSTOM:
        case PX_FX_TRACE_CONTOUR:
            return 3;
        case PX_FX_FRAGMENT:
            return 5;
        /*
         * Não local, global ou ancorado na origem do raster: pixelizar (grade
         * ancorada no canto do raster), vinheta e nuvens (distância do centro),
         * ruído (sorteio por posição), equalização/auto-tom (histograma) e os
         * deslocamentos (twirl, pellizco, onda, deslocar). Fallback: o
         * compositor usa o documento inteiro, como sempre fez.
         */
        default:
            return -1;
    }
}

/* ---------------------------------------------------------------------------
 * Aplicação
 * ------------------------------------------------------------------------- */

void px_effect_run(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    if (px_gpu_try_effect(e, src, dst)) return;
    const PxEffectInfo *info = px_effect_info(e->kind);
    if (info && info->run) info->run(e, src, dst);
    else if (info && info->run_weighted) info->run_weighted(e, src, NULL, dst);
    else fx_copy(src, dst);
}

bool px_effect_apply(PxDocument *d, int layer_index, const PxRaster *original, const PxEffect *e) {
    if (layer_index < 0 || layer_index >= d->layer_count) return false;
    PxLayer *l = &d->layers[layer_index];
    if (!px_layer_accepts_pixels(l) || px_doc_layer_locked(d, layer_index)) return false;

    PxRaster *out = px_raster_new(original->width, original->height);
    const PxEffectInfo *info = px_effect_info(e->kind);
    if (info && info->run_weighted && d->selection) {
        /* pesos da seleção nas coordenadas da camada (Média usa só os selecionados) */
        PxMask *weight = px_mask_new(original->width, original->height);
#pragma omp parallel for schedule(static)
        for (int y = 0; y < weight->height; ++y)
            for (int x = 0; x < weight->width; ++x)
                weight->data[(size_t)y * (size_t)weight->width + (size_t)x] =
                    px_byte(px_doc_selection_weight(d, x + l->x, y + l->y));
        info->run_weighted(e, original, weight, out);
        px_mask_release(weight);
    } else if (info && info->run_weighted) {
        info->run_weighted(e, original, NULL, out);
    } else {
        px_effect_run(e, original, out);
    }

    if (d->selection) {
        /* resultado = original + (efeito − original) · seleção */
#pragma omp parallel for schedule(static)
        for (int y = 0; y < out->height; ++y) {
            for (int x = 0; x < out->width; ++x) {
                float w = px_doc_selection_weight(d, x + l->x, y + l->y);
                uint8_t *o = px_raster_at(out, x, y);
                const uint8_t *s = px_raster_at(original, x, y);
                if (w <= 0.0f) {
                    memcpy(o, s, 4);
                } else if (w < 1.0f) {
                    for (int c = 0; c < 4; ++c) o[c] = (uint8_t)((float)s[c] + ((float)o[c] - (float)s[c]) * w + 0.5f);
                }
            }
        }
    }
    px_raster_release(l->pixels);
    l->pixels = out;
    return true;
}
