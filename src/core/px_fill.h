/*
 * px_fill.h — regiões por semelhança de cor, preenchimento, degradê, copiar/apagar
 * (especificacao/04 e 05). Todas as funções de escrita agem na camada ativa,
 * respeitam a seleção e devolvem em *dirty a área alterada do documento.
 */
#ifndef PX_FILL_H
#define PX_FILL_H

#include "px_document.h"

/* Formas do degradê entre o início (x0, y0) e o fim (x1, y1) do arrasto. A ordem é gravada nas opções. */
typedef enum PxGradientKind {
    PX_GRADIENT_LINEAR,    /* ao longo do arrasto */
    PX_GRADIENT_RADIAL,    /* círculos em volta do início; o fim dá o raio */
    PX_GRADIENT_ANGLE,     /* varredura anti-horária em volta do início, a partir da direção do arrasto */
    PX_GRADIENT_REFLECTED, /* linear espelhado para os dois lados do início */
    PX_GRADIENT_DIAMOND,   /* losango em volta do início; o fim dá um dos vértices */
    PX_GRADIENT_COUNT
} PxGradientKind;

/*
 * Máscara (do tamanho de src) com os pixels parecidos com o pixel (x, y):
 * diferença ≤ tolerância em cada canal RGBA. NULL se (x, y) estiver fora.
 */
PxMask *px_similar_region(const PxRaster *src, int x, int y, int tolerance, bool contiguous);

/* Preenche com a cor, ponderado por mask (NULL = tudo) e pela seleção. */
bool px_fill_mask(PxDocument *d, const PxMask *mask, PxColor8 color, float opacity, PxRect *dirty);

/* Borracha mágica (especificacao/19): alfa × (1 − mask × opacity × seleção). mask em
 * coordenadas do documento. true só se algum alfa mudou; false se a camada não aceitar
 * pixels, se mask for vazia ou se nada mudar (a camada pode ter sido preparada). */
bool px_erase_mask(PxDocument *d, const PxMask *mask, float opacity, PxRect *dirty);

/* Como a cor chega à camada em Editar > Preencher e Contornar. */
typedef struct PxFillOptions {
    PxColor8 color;
    float opacity;         /* 0..1, multiplica o alfa da cor */
    PxBlendMode mode;      /* a cor entra como uma camada com este modo sobre os pixels atuais */
    bool preserve_alpha;   /* só onde a camada já tem pixels; a transparência não muda */
    bool ignore_selection; /* o peso vem apenas de `mask` (traço fora da seleção) */
    const PxRaster *pattern; /* NULL = a cor; senão o padrão, repetido a partir do canto da tela (especificacao/19) */
} PxFillOptions;

/*
 * Preenchimento com modo de mesclagem, ponderado por mask (NULL = tudo) e pela
 * seleção. false, sem alterar nada, se a camada não aceitar pixels ou se a área
 * de trabalho for vazia.
 */
bool px_fill_blend(PxDocument *d, const PxMask *mask, const PxFillOptions *options, PxRect *dirty);

/* Torna transparente a seleção (ou a camada inteira, sem seleção). */
bool px_erase_selection(PxDocument *d, PxRect *dirty);

bool px_draw_gradient(PxDocument *d, float x0, float y0, float x1, float y1, PxGradientKind kind,
                      PxColor8 c0, PxColor8 c1, float opacity, PxRect *dirty);

/* ---- degradê com várias paradas (especificacao/19) ---- */

#define PX_GRADIENT_MAX_STOPS 16

/* Parada: posição 0..1 e cor RGBA 0..1 não pré-multiplicada (a opacidade também é interpolada). */
typedef struct PxGradientStop {
    float position;
    float color[4];
} PxGradientStop;

/* Paradas em ordem de posição; entre duas paradas a cor vai em linha reta. Cópia por valor. */
typedef struct PxGradient {
    int count; /* 2..PX_GRADIENT_MAX_STOPS */
    PxGradientStop stops[PX_GRADIENT_MAX_STOPS];
} PxGradient;

/* count na faixa, posições finitas 0..1 em ordem não decrescente, cores finitas 0..1. */
bool px_gradient_valid(const PxGradient *g);
/* Duas paradas: c0 em 0 e c1 em 1. */
void px_gradient_from_colors(PxGradient *g, const float c0[4], const float c1[4]);
/* Espelha: a posição p vira 1 − p (Inverter). */
void px_gradient_reverse(PxGradient *g);
/* Cor na posição t (limitada a 0..1). */
void px_gradient_sample(const PxGradient *g, float t, float out[4]);
/* Como px_draw_gradient, com as paradas no lugar das duas cores. false se g for inválido. */
bool px_draw_gradient_stops(PxDocument *d, float x0, float y0, float x1, float y1, PxGradientKind kind,
                            const PxGradient *g, float opacity, PxRect *dirty);

/* ---- camadas de preenchimento (especificacao/17) ---- */

typedef enum PxFillKind {
    PX_FILL_SOLID,
    PX_FILL_GRADIENT,
    PX_FILL_PATTERN, /* especificacao/19 */
    PX_FILL_KIND_COUNT
} PxFillKind;

#define PX_FILL_SCALE_MIN 0.1f
#define PX_FILL_SCALE_MAX 10.0f

/*
 * Como gerar os pixels de uma camada de preenchimento. As cores são float 0..1,
 * RGBA não pré-multiplicado: o mesmo dado serve quando o motor tiver 16 bits.
 */
typedef struct PxFillSpec {
    PxFillKind kind;
    float color[4];  /* cor sólida, ou o início do degradê */
    float color2[4]; /* fim do degradê */
    PxGradientKind gradient;
    float angle; /* graus, anti-horário a partir da direita; 90 = de baixo para cima */
    float scale; /* PX_FILL_SCALE_MIN..MAX; 1 = o degradê atravessa a tela; no padrão, o tamanho do ladrilho */
    bool reverse;
    /* especificacao/19 (.apx versão 5) */
    PxGradient stops; /* degradê: count 0 = de color a color2; senão, as paradas */
    PxRaster *pattern; /* padrão: retido pela especificação (px_fill_spec_copy/clear) */
} PxFillSpec;

/* Valores dentro das faixas acima e números finitos; o padrão precisa de pixels. */
bool px_fill_spec_valid(const PxFillSpec *s);
/* Cópia que retém o padrão; dst não precisa estar inicializado. */
void px_fill_spec_copy(PxFillSpec *dst, const PxFillSpec *src);
/* Solta o padrão retido (os demais campos ficam). */
void px_fill_spec_clear(PxFillSpec *s);
/* Especificação inicial: cor da frente; degradê da frente para o fundo, 90°, escala 1. */
void px_fill_spec_default(PxFillSpec *s, PxFillKind kind, PxColor8 fg, PxColor8 bg);
/*
 * Escreve os pixels gerados em dst, que cobre o retângulo (x, y, dst->width,
 * dst->height) de uma tela doc_w × doc_h. O degradê fica centrado na tela.
 */
void px_fill_spec_render(const PxFillSpec *s, PxRaster *dst, int x, int y, int doc_w, int doc_h);

/* Pixels da camada ativa dentro da seleção (alfa × seleção). Devolve a área copiada. */
PxRaster *px_copy_selection(const PxDocument *d, PxRect *area);
/* O mesmo, com a imagem composta de todas as camadas visíveis no lugar da camada ativa. */
PxRaster *px_copy_merged(const PxDocument *d, PxRect *area);

#endif
