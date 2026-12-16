/*
 * px_paint.h — traços de pincel, lápis, borracha e retoque (especificacao/05, 18 e 19).
 *
 * Uso:
 *   PxStroke s;
 *   if (px_stroke_begin(&s, doc, &brush, PX_PAINT_BRUSH, cor)) {
 *       px_stroke_to_pressure(&s, doc, x, y, pressao); // a cada movimento do mouse
 *       ...
 *       px_stroke_catch_up(&s, doc);                   // alcança o ponteiro (suavização)
 *       px_stroke_end(&s);
 *   }
 */
#ifndef PX_PAINT_H
#define PX_PAINT_H

#include "px_document.h"

typedef struct PxBrush {
    float size;     /* diâmetro em px, 1..1000 */
    float hardness; /* 0..1 */
    float opacity;  /* 0..1: intensidade máxima do traço (exposição/intensidade no retoque) */
    float flow;     /* 0..1: quanto cada carimbo acrescenta */
    float spacing;  /* fração do diâmetro entre carimbos */
    float angle;     /* graus, -180..180: inclinação do eixo maior da ponta */
    float roundness; /* 0.01..1: eixo menor / eixo maior (1 = círculo) */
    bool pressure_size;    /* a pressão da caneta controla o tamanho */
    bool pressure_opacity; /* a pressão da caneta controla a opacidade */
    float min_size;        /* 0..1: fração do tamanho com pressão zero */
    float smoothing;       /* 0..1: suavização do percurso; a ferramenta converte em raio */
    int tip;               /* 0 = ponta redonda/elíptica; n > 0 = ponta amostrada n do editor (especificacao/19) */
} PxBrush;

typedef enum PxPaintMode {
    PX_PAINT_BRUSH,
    PX_PAINT_PENCIL,
    PX_PAINT_ERASER,
    PX_PAINT_CLONE,
    PX_PAINT_DODGE,   /* superexposição: clareia */
    PX_PAINT_BURN,    /* subexposição: escurece */
    PX_PAINT_SPONGE,  /* esponja: satura ou dessatura */
    PX_PAINT_BLUR,    /* desfoque, acumulado a cada carimbo */
    PX_PAINT_SHARPEN, /* nitidez, acumulada a cada carimbo */
    PX_PAINT_SMUDGE,  /* borrar: arrasta a cor sob a ponta */
    PX_PAINT_MARK,    /* só marca a área (prévia da recuperação para manchas) */
    /* leva 3b (especificacao/19) */
    PX_PAINT_HISTORY,       /* pincel do histórico: volta aos pixels de px_stroke_set_source */
    PX_PAINT_BG_ERASE,      /* borracha de fundo: apaga só as cores parecidas com a amostra */
    PX_PAINT_COLOR_REPLACE, /* substituição de cor: matiz e saturação da cor nas cores parecidas */
    PX_PAINT_PATTERN,       /* carimbo de padrão: a origem (px_stroke_set_source) repetida como tinta */
    PX_PAINT_MODE_COUNT
} PxPaintMode;

/* Eixos da pintura simétrica (px_stroke_set_symmetry); combináveis. */
enum {
    PX_SYMMETRY_VERTICAL = 1,   /* espelha da esquerda para a direita, em volta de x = cx */
    PX_SYMMETRY_HORIZONTAL = 2  /* espelha de cima para baixo, em volta de y = cy */
};

/* Faixa de tons da superexposição e da subexposição. */
typedef enum PxToneRange {
    PX_TONE_SHADOWS,
    PX_TONE_MIDTONES,
    PX_TONE_HIGHLIGHTS,
    PX_TONE_COUNT
} PxToneRange;

typedef struct PxPaintOptions {
    PxToneRange range; /* superexposição e subexposição */
    bool saturate;     /* esponja: true satura, false dessatura */
    bool finger;       /* borrar: o primeiro carimbo leva a cor da frente */
    /* borracha de fundo e substituição de cor */
    int tolerance;     /* 0..255: diferença máxima por canal RGB em relação à amostra */
    bool contiguous;   /* só as cores parecidas ligadas ao centro do carimbo */
    bool sample_once;  /* a amostra é a do primeiro carimbo (senão, o centro de cada carimbo) */
    bool protect_fg;   /* borracha de fundo: não apaga as cores parecidas com a cor da frente */
} PxPaintOptions;

typedef struct PxStroke {
    bool active;
    PxBrush brush;
    PxPaintMode mode;
    PxPaintOptions options;
    PxColor8 color;
    int layer;
    PxRaster *base;  /* pixels da camada antes do traço */
    float *coverage; /* cobertura acumulada no traço, um float por pixel da camada */
    float last_x, last_y, last_pressure, carry;
    bool has_last;
    PxRect dirty; /* área do documento alterada desde o último px_stroke_take_dirty */
    PxRect touched; /* área do documento alterada em todo o traço */
    int sample_dx, sample_dy; /* clone: origem relativa ao destino, em pixels */
    bool changed; /* algum pixel realmente mudou neste traço */

    /* ponta elíptica, calculada uma vez por traço */
    float tip_cos, tip_sin, tip_inv_round;

    /* suavização: a ponta segue o ponteiro a esta distância (px do documento) */
    float lag_radius;
    float target_x, target_y, target_pressure;
    bool has_target;

    /* borrar e retoque acumulado: amostra carregada e área de trabalho */
    float *patch;   /* RGBA pré-multiplicado, patch_side² pixels */
    int patch_side; /* lado da amostra, em px */
    bool patch_ready;
    uint8_t *scratch; /* cópia da área sob o carimbo (desfoque/nitidez) */
    size_t scratch_size;

    /* pincel do histórico: pixels de origem e o canto deles no documento */
    PxRaster *source;
    int source_x, source_y;
    /* borracha de fundo e substituição de cor: cor amostrada */
    PxColor8 sample;
    bool has_sample;
    /* simetria e ponta amostrada */
    int symmetry;
    float sym_cx, sym_cy;
    float flip_x, flip_y; /* ±1 durante o carimbo espelhado */
    PxMask *tip;          /* NULL = ponta redonda/elíptica; senão, a forma amostrada */

    /* Traço em máscara (px_stroke_begin_mask): no lugar dos pixels da camada. */
    PxMask *target_mask;   /* não é dono: a máscara da camada ou a seleção do documento */
    PxMask *base_mask;     /* valores antes do traço */
    int origin_x, origin_y; /* canto da máscara no documento */
    bool selection_weighted;
    uint8_t value; /* tom pintado: 255 mostra/seleciona, 0 esconde */
} PxStroke;

void px_brush_init(PxBrush *b, float size, float hardness);
/* Limita os campos às faixas válidas; NaN vira o valor padrão do campo. */
PxBrush px_brush_clamped(const PxBrush *b);

/* Falha (false) se a camada ativa estiver bloqueada. */
bool px_stroke_begin(PxStroke *s, PxDocument *d, const PxBrush *b, PxPaintMode mode, PxColor8 color);
/* Como px_stroke_begin, com as opções do retoque (NULL = padrão). */
bool px_stroke_begin_ex(PxStroke *s, PxDocument *d, const PxBrush *b, PxPaintMode mode, PxColor8 color,
                        const PxPaintOptions *options);
/*
 * Traço numa máscara de 8 bits (máscara de camada ou máscara rápida), com o mesmo
 * espaçamento, ponta e fluxo do pincel. `mask` precisa já ser exclusiva
 * (px_mask_make_unique) e continuar viva até px_stroke_end; (origin_x, origin_y)
 * é o canto dela no documento. `hard` usa a ponta do lápis. Com
 * selection_weighted, a seleção do documento limita o traço (máscara de camada);
 * sem ela, o traço é livre (máscara rápida: pinta a própria seleção).
 */
bool px_stroke_begin_mask(PxStroke *s, PxMask *mask, int origin_x, int origin_y, bool selection_weighted,
                          const PxBrush *b, bool hard, uint8_t value);
/* Suavização: raio, em px do documento, pelo qual a ponta segue o ponteiro (0 = sem atraso). */
void px_stroke_set_lag(PxStroke *s, float radius);
/* Pincel do histórico e carimbo de padrão: pixels de origem (retidos) com o canto em (x, y)
 * do documento. No carimbo de padrão a origem se repete nas duas direções. */
void px_stroke_set_source(PxStroke *s, PxRaster *source, int x, int y);
/* Pintura simétrica (PX_SYMMETRY_*) em volta de (cx, cy), em px do documento; 0 desliga. */
void px_stroke_set_symmetry(PxStroke *s, int axes, float cx, float cy);
/* Ponta amostrada (retida): 255 = tinta cheia. A forma ocupa o diâmetro do pincel no lado
 * maior; ângulo e redondeza continuam valendo; a dureza é ignorada. NULL volta à ponta redonda. */
void px_stroke_set_tip(PxStroke *s, PxMask *tip);
/* Ponta amostrada a partir de pixels: escuro e opaco = tinta. Recorta a área sem tinta e
 * reduz para no máximo max_side px no lado maior. NULL se não houver tinta. */
PxMask *px_tip_from_raster(const PxRaster *src, PxRect area, const PxMask *selection, int max_side);
/* Pinta até (x, y), em coordenadas do documento, respeitando o espaçamento. */
void px_stroke_to(PxStroke *s, PxDocument *d, float x, float y);
/* Idem, com a pressão da caneta (0..1; fora da faixa ou NaN conta como 1). */
void px_stroke_to_pressure(PxStroke *s, PxDocument *d, float x, float y, float pressure);
/* Com suavização, leva a ponta até a última posição do ponteiro. */
void px_stroke_catch_up(PxStroke *s, PxDocument *d);
void px_stroke_end(PxStroke *s);
PxRect px_stroke_take_dirty(PxStroke *s);

/* Fórmulas do retoque por pixel (valores 0..1), expostas para testes e prévias. */
float px_tone_weight(PxToneRange range, float luma);
void px_dodge_burn_rgb(float rgb[3], float amount, PxToneRange range, bool burn);
void px_sponge_rgb(float rgb[3], float amount, bool saturate);

#endif
