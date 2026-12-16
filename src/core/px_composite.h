/*
 * px_composite.h — composição das camadas (especificacao/03).
 */
#ifndef PX_COMPOSITE_H
#define PX_COMPOSITE_H

#include "px_document.h"

/*
 * Compõe as camadas visíveis na região (coordenadas do documento) e grava
 * RGBA de 8 bits em out, linha a linha, com out_stride bytes por linha.
 */
void px_composite_region(const PxDocument *d, PxRect region, uint8_t *out, size_t out_stride);

/*
 * Até onde a composição espalha uma mudança: soma dos alcances dos ajustes espaciais e
 * dos estilos de camada (0 sem nenhum), ou -1 se algum ajuste for não local. Um pixel
 * mudado em (x, y) só muda a imagem composta até essa distância; é a mesma folga que
 * px_composite_region lê em volta da região.
 */
int px_composite_halo(const PxDocument *d);

/* Composição do documento inteiro (fundo transparente). */
PxRaster *px_composite(const PxDocument *d);

/* Compõe uma camada (com modo e opacidade) sobre dst, que ocupa (dst_x, dst_y) no documento. */
void px_composite_layer_onto(PxRaster *dst, int dst_x, int dst_y, const PxLayer *layer);
/*
 * Como px_composite_layer_onto, mas recortada pelo alfa de dst ("fonte por cima",
 * W3C source-atop com o modo da camada): a cor muda só onde dst já tem pixels e o
 * alfa de dst não muda. É assim que uma camada recortada entra na sua base.
 */
void px_composite_layer_atop(PxRaster *dst, int dst_x, int dst_y, const PxLayer *layer);

/* Pixels de uma camada recortados à área do documento. */
PxRaster *px_layer_to_canvas(const PxDocument *d, int index);

/* Cor no ponto: composição de todas as camadas ou só da ativa. */
PxColor8 px_doc_sample(const PxDocument *d, int x, int y, bool all_layers);

#endif
