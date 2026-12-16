/*
 * px_blur.h — desfoques sobre buffers float, com qualquer número de canais.
 *
 * Serve às imagens (4 canais, alfa pré-multiplicado — ver fx/fx_blur.c) e às
 * máscaras (1 canal — difusão da seleção). Bordas: o valor da borda é repetido.
 */
#ifndef PX_BLUR_H
#define PX_BLUR_H

#include "px_base.h"

/* Desfoque de caixa: média de uma janela quadrada de lado 2·radius + 1. */
void px_blur_box(float *buf, int width, int height, int channels, int radius);

/*
 * Desfoque gaussiano de desvio padrão sigma. Para sigma pequeno usa a
 * convolução exata; para sigma grande, três desfoques de caixa que a aproximam
 * com custo constante por pixel.
 */
void px_blur_gaussian(float *buf, int width, int height, int channels, float sigma);

#endif
