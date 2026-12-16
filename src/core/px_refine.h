/*
 * px_refine.h — refinar seleção (especificacao/24): a borda da seleção acompanha
 * a imagem numa faixa de largura `radius` (filtro guiado em cores: He, Sun & Tang,
 * 2010), depois suavizar, difusão, contraste e deslocar borda, nesta ordem.
 * Só algoritmo sobre máscara e raster do tamanho do documento.
 */
#ifndef PX_REFINE_H
#define PX_REFINE_H

#include "px_mask.h"
#include "px_raster.h"

typedef struct PxRefineOptions {
    float radius;   /* 0..250 px: faixa em volta da borda em que o alfa vem da imagem */
    float smooth;   /* 0..100: tira serrilhado (desfoque curto refeito pelo contraste) */
    float feather;  /* 0..250 px: difusão gaussiana */
    float contrast; /* 0..100 %: endurece a transição */
    float shift;    /* −100..100 px: borda para fora (+) ou para dentro (−) */
} PxRefineOptions;

#define PX_REFINE_MAX_RADIUS 250.0f
#define PX_REFINE_MAX_SHIFT 100.0f

void px_refine_defaults(PxRefineOptions *o);
/* Todos os campos finitos e na faixa. */
bool px_refine_valid(const PxRefineOptions *o);

/*
 * Máscara nova do tamanho de `selection`, refinada contra `image` (mesmo
 * tamanho; alfa não premultiplicado — a cor é composta sobre preto para guiar).
 * NULL se os tamanhos não baterem ou as opções forem inválidas.
 */
PxMask *px_mask_refine(const PxMask *selection, const PxRaster *image, const PxRefineOptions *o);

#endif
