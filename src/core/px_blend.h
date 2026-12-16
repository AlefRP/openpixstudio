/*
 * px_blend.h — modos de mesclagem e a operação "camada sobre fundo".
 * Fórmulas: especificacao/03-composicao-e-mesclagem.md (W3C Compositing and Blending).
 */
#ifndef PX_BLEND_H
#define PX_BLEND_H

#include "px_base.h"

typedef enum PxBlendMode {
    PX_BLEND_NORMAL,
    PX_BLEND_DISSOLVE,
    PX_BLEND_DARKEN,
    PX_BLEND_MULTIPLY,
    PX_BLEND_COLOR_BURN,
    PX_BLEND_LINEAR_BURN,
    PX_BLEND_DARKER_COLOR,
    PX_BLEND_LIGHTEN,
    PX_BLEND_SCREEN,
    PX_BLEND_COLOR_DODGE,
    PX_BLEND_LINEAR_DODGE,
    PX_BLEND_LIGHTER_COLOR,
    PX_BLEND_OVERLAY,
    PX_BLEND_SOFT_LIGHT,
    PX_BLEND_HARD_LIGHT,
    PX_BLEND_VIVID_LIGHT,
    PX_BLEND_LINEAR_LIGHT,
    PX_BLEND_PIN_LIGHT,
    PX_BLEND_HARD_MIX,
    PX_BLEND_DIFFERENCE,
    PX_BLEND_EXCLUSION,
    PX_BLEND_SUBTRACT,
    PX_BLEND_DIVIDE,
    PX_BLEND_HUE,
    PX_BLEND_SATURATION,
    PX_BLEND_COLOR,
    PX_BLEND_LUMINOSITY,
    PX_BLEND_COUNT
} PxBlendMode;

/* Rótulo em português para a interface. */
const char *px_blend_name(PxBlendMode mode);
/* Identificador estável gravado no arquivo .apx. */
const char *px_blend_id(PxBlendMode mode);
/* Desconhecido → PX_BLEND_NORMAL. */
PxBlendMode px_blend_from_id(const char *id);

/* B(Cb, Cs): cor misturada, sem alfa. */
void px_blend_rgb(PxBlendMode mode, const float cb[3], const float cs[3], float out[3]);

/*
 * dst ← src sobre dst, ambos RGBA float não pré-multiplicados.
 * src[3] já deve incluir a opacidade da camada. Dissolver é tratado pelo chamador
 * (vira Normal com alfa 0 ou 1), porque depende da posição do pixel.
 */
void px_blend_over(PxBlendMode mode, float dst[4], const float src[4]);

#endif
