/*
 * px_histogram.h — distribuição dos tons de uma imagem.
 *
 * Quatro curvas de 256 posições: quantos pixels têm cada valor de luminosidade,
 * de vermelho, de verde e de azul. Pixels totalmente transparentes não contam.
 */
#ifndef PX_HISTOGRAM_H
#define PX_HISTOGRAM_H

#include "px_raster.h"

#define PX_HISTOGRAM_CHANNELS 4 /* 0 = luminosidade, 1 = vermelho, 2 = verde, 3 = azul */

typedef struct PxHistogram {
    uint32_t bins[PX_HISTOGRAM_CHANNELS][256];
    uint32_t peak;  /* maior contagem entre os canais (para a escala do gráfico) */
    uint64_t total; /* pixels considerados */
} PxHistogram;

/* Para imagens grandes lê uma amostra regular de pixels: o desenho não muda e fica rápido. */
void px_histogram_compute(const PxRaster *r, PxHistogram *out);

#endif
