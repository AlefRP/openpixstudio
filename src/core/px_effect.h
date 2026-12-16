/*
 * px_effect.h — ajustes de cor e filtros (especificacao/06-ajustes-e-filtros.md).
 *
 * Cada efeito é um módulo: uma função que transforma uma imagem e uma DESCRIÇÃO
 * (PxEffectInfo) com identificador, nome, grupo de menu e parâmetros. O registro
 * em px_effect.c junta todos. A interface lê as descrições e monta menus e
 * diálogos sozinha — acrescentar um filtro não exige mexer nela.
 *
 * Para criar um efeito:
 *   1. acrescente um valor em PxEffectKind (a ordem é a ordem nos menus);
 *   2. escreva a função e o PxEffectInfo num arquivo de src/core/fx/;
 *   3. registre o PxEffectInfo na tabela de px_effect.c.
 */
#ifndef PX_EFFECT_H
#define PX_EFFECT_H

#include "px_curve.h"
#include "px_document.h"
#include "px_param.h"

typedef enum PxEffectKind {
    /* ---- ajustes (pixel a pixel): Imagem → Ajustes ---- */
    PX_FX_BRIGHTNESS_CONTRAST,
    PX_FX_LEVELS,
    PX_FX_CURVES,
    PX_FX_EXPOSURE,
    PX_FX_VIBRANCE,
    PX_FX_HUE_SATURATION,
    PX_FX_COLOR_BALANCE,
    PX_FX_BLACK_WHITE,
    PX_FX_PHOTO_FILTER,
    PX_FX_TEMPERATURE,
    PX_FX_CHANNEL_MIXER,
    PX_FX_SELECTIVE_COLOR,
    PX_FX_INVERT,
    PX_FX_POSTERIZE,
    PX_FX_THRESHOLD,
    PX_FX_GRADIENT_MAP,
    PX_FX_DESATURATE,
    PX_FX_REPLACE_COLOR,
    PX_FX_SHADOWS_HIGHLIGHTS,
    PX_FX_HDR_TONING,
    PX_FX_EQUALIZE,
    PX_FX_AUTO_TONE,
    PX_FX_AUTO_CONTRAST,
    PX_FX_AUTO_COLOR,
    /* ---- filtros (usam a vizinhança): menu Filtro ---- */
    PX_FX_GAUSSIAN_BLUR,
    PX_FX_BOX_BLUR,
    PX_FX_MOTION_BLUR,
    PX_FX_SHARPEN,
    PX_FX_UNSHARP_MASK,
    PX_FX_ADD_NOISE,
    PX_FX_MEDIAN,
    PX_FX_PIXELATE,
    PX_FX_FIND_EDGES,
    PX_FX_EMBOSS,
    PX_FX_GLOW,
    PX_FX_OIL_PAINT,
    PX_FX_SOLARIZE,
    PX_FX_VIGNETTE,
    PX_FX_TWIRL,
    PX_FX_PINCH,
    PX_FX_WAVE,
    PX_FX_CLOUDS,
    PX_FX_HIGH_PASS,
    PX_FX_OFFSET,
    PX_FX_MINIMUM,
    PX_FX_MAXIMUM,
    /* ---- leva 4 (especificacao/22); a ordem dentro de cada grupo é a do menu ---- */
    PX_FX_AVERAGE,
    PX_FX_RADIAL_BLUR,
    PX_FX_SURFACE_BLUR,
    PX_FX_SMART_BLUR,
    PX_FX_LENS_BLUR,
    PX_FX_TILT_SHIFT,
    PX_FX_IRIS_BLUR,
    PX_FX_SMART_SHARPEN,
    PX_FX_REDUCE_NOISE,
    PX_FX_DUST_SCRATCHES,
    PX_FX_DESPECKLE,
    PX_FX_COLOR_HALFTONE,
    PX_FX_CRYSTALLIZE,
    PX_FX_FACET,
    PX_FX_FRAGMENT,
    PX_FX_MEZZOTINT,
    PX_FX_POINTILLIZE,
    PX_FX_POLAR_COORDINATES,
    PX_FX_RIPPLE,
    PX_FX_SHEAR,
    PX_FX_SPHERIZE,
    PX_FX_ZIGZAG,
    PX_FX_DIFFERENCE_CLOUDS,
    PX_FX_FIBERS,
    PX_FX_LENS_FLARE,
    PX_FX_LIGHTING,
    PX_FX_DIFFUSE,
    PX_FX_EXTRUDE,
    PX_FX_TILES,
    PX_FX_TRACE_CONTOUR,
    PX_FX_WIND,
    PX_FX_HSB_HSL,
    PX_FX_CUSTOM,
    PX_FX_NTSC_COLORS,
    PX_FX_DEINTERLACE,
    PX_FX_COUNT
} PxEffectKind;

#define PX_FX_FIRST_FILTER PX_FX_GAUSSIAN_BLUR

/* Grupo de menu. Os ajustes ficam em Imagem → Ajustes; os demais são submenus de Filtro. */
typedef enum PxEffectGroup {
    PX_FXG_ADJUST,
    PX_FXG_BLUR,
    PX_FXG_SHARPEN,
    PX_FXG_NOISE,
    PX_FXG_PIXELATE,
    PX_FXG_STYLIZE,
    PX_FXG_DISTORT,
    PX_FXG_RENDER,
    PX_FXG_OTHER,
    PX_FXG_VIDEO,
    PX_FXG_COUNT
} PxEffectGroup;

/* Cor seletiva usa 38 (9 faixas × 4 tintas + 2 listas); projetos .opx v6 gravam a contagem. */
#define PX_FX_MAX_PARAMS 40
#define PX_CURVE_CHANNELS 4 /* 0 = RGB (todos), 1 = vermelho, 2 = verde, 3 = azul */

/* Um efeito com seus valores. Só dados simples: pode ser copiado e comparado. */
typedef struct PxEffect {
    PxEffectKind kind;
    float v[PX_FX_MAX_PARAMS];        /* valores, na ordem de PxEffectInfo.params */
    PxCurve curve[PX_CURVE_CHANNELS]; /* usado pelos efeitos com uses_curves */
    uint32_t seed;                    /* efeitos com sorteio (ruído, nuvens) */
    PxColor8 fg, bg;                  /* cores de frente e fundo, para os efeitos com uses_colors */
} PxEffect;

/* Lê src inteiro e grava em dst (mesmo tamanho, buffers distintos). */
typedef void (*PxEffectFn)(const PxEffect *e, const PxRaster *src, PxRaster *dst);
/* Como PxEffectFn, para efeitos que dependem de quais pixels estão selecionados (Média):
 * weight tem o tamanho de src (0..255) ou é NULL quando não há seleção. */
typedef void (*PxEffectWeightedFn)(const PxEffect *e, const PxRaster *src, const PxMask *weight, PxRaster *dst);

/* Como a interface dispõe os parâmetros. */
typedef enum PxEffectLayout {
    PX_FX_LAYOUT_LIST,   /* um controle por linha */
    PX_FX_LAYOUT_KERNEL5 /* os 25 primeiros formam uma grade 5 × 5 (núcleo de convolução) */
} PxEffectLayout;

typedef struct PxEffectInfo {
    const char *id;   /* identificador estável, em inglês (ex.: "gaussian_blur") */
    const char *name; /* nome para a interface (ex.: "Desfoque gaussiano") */
    PxEffectGroup group;
    PxEffectFn run;
    bool starts_section; /* a interface põe um separador de menu antes deste item */
    bool uses_curves;
    bool uses_colors;
    PxEffectLayout layout;
    PxEffectWeightedFn run_weighted; /* opcional: usado por px_effect_apply quando há seleção */
    int param_count;
    PxParam params[PX_FX_MAX_PARAMS];
    /* Páginas: when[i] = "id=valor" faz a interface mostrar o parâmetro i só quando a
     * lista `id` vale `valor` (ex.: a saída do misturador); NULL = sempre. O valor
     * escondido continua guardado e valendo. */
    const char *when[PX_FX_MAX_PARAMS];
} PxEffectInfo;

/* ---- registro ---- */

const PxEffectInfo *px_effect_info(PxEffectKind kind);
/* PX_FX_COUNT se o identificador não existir. */
PxEffectKind px_effect_from_id(const char *id);
const char *px_effect_name(PxEffectKind kind);
const char *px_effect_group_name(PxEffectGroup group);
static inline bool px_effect_is_filter(PxEffectKind kind) { return kind >= PX_FX_FIRST_FILTER; }
/* false para efeitos sem nada a ajustar (aplicados direto, sem diálogo). */
bool px_effect_has_params(PxEffectKind kind);

/* ---- valores ---- */

/* Preenche com os valores padrão do tipo. */
void px_effect_init(PxEffect *e, PxEffectKind kind);
/* Índice do parâmetro pelo identificador; -1 se não existir. */
int px_effect_param_index(PxEffectKind kind, const char *param_id);
/* Define um valor respeitando os limites do parâmetro. false se o parâmetro não existir. */
bool px_effect_set(PxEffect *e, const char *param_id, float value);
/* Valor do parâmetro; 0 se não existir. */
float px_effect_get(const PxEffect *e, const char *param_id);
bool px_effect_equal(const PxEffect *a, const PxEffect *b);

/*
 * Alcance espacial do efeito em pixels: quanto do redor o resultado precisa ler.
 * 0 = pontual (cada pixel só depende dele mesmo); n > 0 = vizinhança finita
 * (convolução/morfologia de raio <= n); -1 = não local, global (histograma) ou
 * ancorado na origem do raster (grade, vinheta, ruído, deslocamentos): nesse caso
 * o compositor só preserva a semântica composto o documento inteiro.
 */
int px_effect_reach(const PxEffect *e);

/* ---- aplicação ---- */

void px_effect_run(const PxEffect *e, const PxRaster *src, PxRaster *dst);

/*
 * Substitui os pixels da camada pelo efeito aplicado a `original`, ponderado pela
 * seleção. `original` deve ter o tamanho do raster da camada. false se a camada
 * não aceitar edição de pixels (bloqueada ou de texto).
 */
bool px_effect_apply(PxDocument *d, int layer_index, const PxRaster *original, const PxEffect *e);

/* Desfoque gaussiano reutilizável (pré-multiplica o alfa internamente). */
void px_gaussian_blur(const PxRaster *src, PxRaster *dst, float sigma);

#endif
