/*
 * px_style.h — estilos de camada (especificacao/23): sombra projetada e interna,
 * brilho externo e interno, chanfro e relevo, cetim, sobreposições de cor e de
 * degradê, traçado, opacidade do preenchimento e Mesclar se.
 *
 * O estilo é uma descrição; os pixels da camada não mudam. A composição desenha
 * os efeitos a partir da forma da camada (alfa × máscara) em duas etapas:
 *   1. de fora: sombra projetada, brilho externo e a parte externa do chanfro vão
 *      direto sobre o que está abaixo, cada um com o próprio modo;
 *   2. o corpo: os pixels com a opacidade do preenchimento e, por cima, dentro da
 *      forma, sobreposições, cetim, brilho e sombra internos, traçado e chanfro;
 *      o corpo entra com o modo e a opacidade da camada, ponderado por Mesclar se.
 */
#ifndef PX_STYLE_H
#define PX_STYLE_H

#include "px_base.h"
#include "px_blend.h"
#include "px_raster.h"

struct PxLayer;

typedef enum PxStyleKind {
    PX_STYLE_DROP_SHADOW,
    PX_STYLE_INNER_SHADOW,
    PX_STYLE_OUTER_GLOW,
    PX_STYLE_INNER_GLOW,
    PX_STYLE_BEVEL,
    PX_STYLE_SATIN,
    PX_STYLE_COLOR_OVERLAY,
    PX_STYLE_GRADIENT_OVERLAY,
    PX_STYLE_STROKE,
    PX_STYLE_COUNT
} PxStyleKind;

/* Variantes (campo `variant`). */
enum { PX_GLOW_EDGE, PX_GLOW_CENTER };
enum { PX_BEVEL_INNER, PX_BEVEL_OUTER, PX_BEVEL_EMBOSS, PX_BEVEL_PILLOW };
enum { PX_STYLE_STROKE_OUTSIDE, PX_STYLE_STROKE_INSIDE, PX_STYLE_STROKE_CENTER };
enum { PX_STYLE_GRAD_LINEAR, PX_STYLE_GRAD_RADIAL, PX_STYLE_GRAD_ANGLE, PX_STYLE_GRAD_REFLECTED, PX_STYLE_GRAD_DIAMOND };

/*
 * Um efeito. Os campos valem conforme o tipo (especificacao/23): `color2`,
 * `opacity2` e `blend2` são a sombra do chanfro e o fim do degradê; `invert` é
 * "para baixo" no chanfro, "inverter" no cetim e "reverter" no degradê; `size` é a
 * escala (%) no degradê.
 */
typedef struct PxStyleFx {
    bool enabled;
    PxBlendMode blend, blend2;
    float opacity, opacity2; /* 0..1 */
    PxColor8 color, color2;
    float angle;    /* graus; direção da luz */
    float distance; /* px */
    float spread;   /* 0..1: espalhar (fora) ou contrair (dentro) */
    float size;     /* px */
    float depth;    /* chanfro: 0,01..10 (1 = 100 %) */
    float altitude; /* chanfro: 0..90° */
    float soften;   /* chanfro: 0..16 px */
    int variant;
    bool invert;
} PxStyleFx;

typedef struct PxLayerStyle {
    float fill_opacity;     /* 0..1: só os pixels da camada; os efeitos não mudam */
    uint8_t blend_if[2][4]; /* [0] esta camada, [1] a de baixo: preto de/até, branco de/até (luma) */
    PxStyleFx fx[PX_STYLE_COUNT];
} PxLayerStyle;

/* Forma em números (ABI e .opx): cabeçalho e 20 valores por efeito, na ordem de PxStyleKind. */
#define PX_STYLE_HEAD_VALUES 9
#define PX_STYLE_FX_VALUES 20
#define PX_STYLE_VALUES (PX_STYLE_HEAD_VALUES + PX_STYLE_COUNT * PX_STYLE_FX_VALUES)

const char *px_style_id(PxStyleKind kind);
const char *px_style_name(PxStyleKind kind);

void px_style_fx_default(PxStyleKind kind, PxStyleFx *fx);
/* Nada ligado, preenchimento 100 %, Mesclar se sem efeito; cada efeito com os padrões. */
void px_style_init(PxLayerStyle *s);
/* true se o estilo muda a imagem (algum efeito ligado, preenchimento < 100 % ou Mesclar se). */
bool px_style_active(const PxLayerStyle *s);
bool px_style_equal(const PxLayerStyle *a, const PxLayerStyle *b);
/* Até onde o estilo alcança a partir da forma, em px (0 = só dentro dela). */
int px_style_reach(const PxLayerStyle *s);

void px_style_to_values(const PxLayerStyle *s, float out[PX_STYLE_VALUES]);
/*
 * Lê `count` valores (count ≥ PX_STYLE_VALUES; os que sobram, de versões futuras,
 * são ignorados). false, sem mexer em *s, se algum número não for finito ou sair
 * da faixa — entrada de arquivo e da ABI passa por aqui.
 */
bool px_style_from_values(PxLayerStyle *s, const float *values, int count);

/*
 * Composição (usadas por px_composite.c). `acc` é a área `area` do documento; a
 * camada `l` traz o estilo em l->style. `bounds` é o retângulo de referência do
 * degradê: px_style_bounds(l) para uma camada; o do documento para um grupo achatado
 * (o conteúdo dele dependeria da região composta).
 */
void px_style_composite(const struct PxLayer *l, PxRect bounds, PxRaster *acc, PxRect area, bool atop);
/* Retângulo do conteúdo (alfa > 0) da camada, com o degradê ligado; senão o da camada. */
PxRect px_style_bounds(const struct PxLayer *l);
/*
 * Base de recorte: desenha os efeitos de fora em `acc` (com a opacidade da
 * camada) e devolve o corpo, do tamanho de `area`, sem opacidade nem modo da
 * camada (as recortadas entram por cima dele).
 */
PxRaster *px_style_split(const struct PxLayer *l, PxRect bounds, PxRaster *acc, PxRect area);

/* Distância euclidiana de cada pixel ao pixel "dentro" mais próximo (0 nos de dentro),
 * limitada a `cap`. Felzenszwalb e Huttenlocher (2004), em duas passadas. */
void px_distance_transform(const uint8_t *inside, int width, int height, float cap, float *out);

#endif
