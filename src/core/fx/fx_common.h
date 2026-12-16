/*
 * fx_common.h — uso exclusivo dos arquivos de src/core/fx/: as descrições de cada
 * efeito (registradas em px_effect.c) e as utilidades que eles compartilham.
 */
#ifndef PX_FX_COMMON_H
#define PX_FX_COMMON_H

#include "core/px_effect.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- descrições (uma por efeito) ---- */

/* fx_tone.c */
extern const PxEffectInfo px_fx_brightness_contrast, px_fx_levels, px_fx_curves, px_fx_exposure;
extern const PxEffectInfo px_fx_invert, px_fx_posterize, px_fx_threshold, px_fx_equalize;
extern const PxEffectInfo px_fx_auto_tone, px_fx_auto_contrast, px_fx_solarize;
/* fx_color.c */
extern const PxEffectInfo px_fx_vibrance, px_fx_hue_saturation, px_fx_color_balance, px_fx_black_white;
extern const PxEffectInfo px_fx_photo_filter, px_fx_temperature, px_fx_gradient_map, px_fx_desaturate;
/* fx_blur.c */
extern const PxEffectInfo px_fx_gaussian_blur, px_fx_box_blur, px_fx_motion_blur;
/* fx_sharpen.c */
extern const PxEffectInfo px_fx_sharpen, px_fx_unsharp_mask, px_fx_high_pass;
/* fx_noise.c */
extern const PxEffectInfo px_fx_add_noise, px_fx_median;
/* fx_stylize.c */
extern const PxEffectInfo px_fx_pixelate, px_fx_find_edges, px_fx_emboss, px_fx_glow, px_fx_oil_paint;
extern const PxEffectInfo px_fx_vignette;
/* fx_distort.c */
extern const PxEffectInfo px_fx_twirl, px_fx_pinch, px_fx_wave, px_fx_offset;
/* fx_render.c */
extern const PxEffectInfo px_fx_clouds;
/* fx_morph.c */
extern const PxEffectInfo px_fx_minimum, px_fx_maximum;
/* leva 4 (especificacao/22) */
/* fx_mixer.c */
extern const PxEffectInfo px_fx_channel_mixer, px_fx_selective_color, px_fx_replace_color;
/* fx_local_tone.c (e Cor automática em fx_tone.c) */
extern const PxEffectInfo px_fx_shadows_highlights, px_fx_hdr_toning, px_fx_auto_color;
/* fx_blur.c */
extern const PxEffectInfo px_fx_average, px_fx_radial_blur, px_fx_lens_blur, px_fx_tilt_shift, px_fx_iris_blur;
/* fx_bilateral.c */
extern const PxEffectInfo px_fx_surface_blur, px_fx_smart_blur, px_fx_reduce_noise, px_fx_despeckle;
/* fx_sharpen.c e fx_noise.c */
extern const PxEffectInfo px_fx_smart_sharpen, px_fx_dust_scratches;
/* fx_pixelate.c */
extern const PxEffectInfo px_fx_color_halftone, px_fx_crystallize, px_fx_facet, px_fx_fragment;
extern const PxEffectInfo px_fx_mezzotint, px_fx_pointillize;
/* fx_distort.c */
extern const PxEffectInfo px_fx_polar_coordinates, px_fx_ripple, px_fx_shear, px_fx_spherize, px_fx_zigzag;
/* fx_render.c */
extern const PxEffectInfo px_fx_difference_clouds, px_fx_fibers, px_fx_lens_flare, px_fx_lighting;
/* fx_stylize.c e fx_blocks.c */
extern const PxEffectInfo px_fx_diffuse, px_fx_trace_contour, px_fx_wind, px_fx_extrude, px_fx_tiles;
/* fx_other.c */
extern const PxEffectInfo px_fx_hsb_hsl, px_fx_custom, px_fx_ntsc_colors, px_fx_deinterlace;

/* ---- tabelas por canal ---- */

/* dst ← tabela aplicada a R, G e B; o alfa é copiado. */
void fx_apply_lut(const PxRaster *src, PxRaster *dst, const uint8_t lut[256]);
/* Uma tabela para cada canal. */
void fx_apply_lut3(const PxRaster *src, PxRaster *dst, const uint8_t r[256], const uint8_t g[256],
                   const uint8_t b[256]);
void fx_lut_identity(uint8_t lut[256]);
void fx_copy(const PxRaster *src, PxRaster *dst);

/* ---- cor ---- */

/* Luma Rec. 601 em 0..1. */
static inline float fx_luma(const uint8_t *p) { return (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f; }
static inline float fx_luma_f(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }
/* RGB ↔ HSL, todos em 0..1. */
void fx_rgb_to_hsl(float r, float g, float b, float *h, float *s, float *l);
void fx_hsl_to_rgb(float h, float s, float l, float *r, float *g, float *b);

/* ---- buffers float com alfa pré-multiplicado ----
 * Um pixel transparente pode ter qualquer RGB; pré-multiplicar faz com que ele
 * não "suje" a cor dos vizinhos em desfoques e reamostragens. */
float *fx_to_premultiplied(const PxRaster *src); /* libere com free() */
void fx_from_premultiplied(const float *buf, PxRaster *dst);

typedef enum FxEdge {
    FX_EDGE_CLAMP,       /* fora da imagem repete o pixel da borda */
    FX_EDGE_TRANSPARENT, /* fora da imagem é transparente */
    FX_EDGE_WRAP         /* a imagem se repete como ladrilho */
} FxEdge;

/* Amostra bilinear de um buffer pré-multiplicado (w × h × 4 floats). */
void fx_sample(const float *buf, int w, int h, float x, float y, FxEdge edge, float out[4]);

/* Histograma de luma dos pixels não transparentes; devolve quantos entraram. */
uint64_t fx_luma_histogram(const PxRaster *src, uint64_t hist[256]);

/* ---- utilidades da leva 4 ---- */

/* Plano float (w × h) da luma em 0..1 e o desfoque gaussiano dele (σ em px; σ < 0,1 copia). */
float *fx_luma_plane(const PxRaster *src);
void fx_blur_plane(float *plane, int w, int h, float sigma);
/* Matiz/Saturação/Luminosidade da ficha 06 aplicados a uma cor (0..1, em linha). */
void fx_hsl_shift(float rgb[3], float hue_turns, float saturation, float lightness);
/* Bilateral por partes lineares (fx_bilateral.c): janela quadrada de raio `radius`; o
 * peso de faixa é tenda de meia-largura `range` (níveis 0..255) ou degrau (|Δ| < range). */
void fx_bilateral(const PxRaster *src, PxRaster *dst, int radius, float range, bool step);
/* Ruído de valor suave (grade inteira, interpolação com emenda suavizada), 0..1. */
float fx_value_noise(float x, float y, uint32_t seed);
/* Semente da célula (i, j) de uma grade de lado `cell`, sorteada dentro dela. */
void fx_cell_seed(int i, int j, float cell, uint32_t seed, float *x, float *y);
/* Nuvens da ficha 06 (fx_render.c): valor 0..1 no ponto (x, y). */
float fx_clouds_value(float x, float y, float scale, int octaves, uint32_t seed);

#endif
