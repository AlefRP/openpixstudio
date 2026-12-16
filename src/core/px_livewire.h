/*
 * px_livewire.h — caminho que segue bordas, para o laço magnético (especificacao/19).
 *
 * Mapa de custo a partir da força das bordas (gradiente de Sobel sobre a luma) e caminho
 * de custo mínimo (Dijkstra, vizinhança 8) entre dois pontos, como nas "tesouras
 * inteligentes" da literatura (Mortensen e Barrett, 1995). A busca fica limitada a um
 * retângulo em volta dos dois pontos, para responder a cada movimento do mouse.
 */
#ifndef PX_LIVEWIRE_H
#define PX_LIVEWIRE_H

#include "px_raster.h"

typedef struct PxLiveWire {
    int width, height;
    uint8_t *edge; /* força da borda 0..255 por pixel (255 = a borda mais forte da imagem) */
} PxLiveWire;

/* Calcula as bordas da imagem inteira. false se src for inválido. */
bool px_livewire_init(PxLiveWire *w, const PxRaster *src);
void px_livewire_free(PxLiveWire *w);

/*
 * Ponto de borda mais forte a até `radius` px de (x, y), entre os que passam do
 * contraste mínimo (0..1). Sem nenhum, devolve o próprio ponto (limitado à imagem).
 */
void px_livewire_snap(const PxLiveWire *w, float x, float y, int radius, float contrast, int *out_x, int *out_y);

/*
 * Caminho de custo mínimo de (x0, y0) a (x1, y1), dentro do retângulo dos dois
 * pontos aumentado de `margin` px. Pixels abaixo do contraste mínimo custam como
 * fundo liso. Grava pares x, y (centros de pixel) em *points, do início ao fim,
 * e devolve a quantidade de pontos (0 em erro; o chamador libera com free).
 */
int px_livewire_path(const PxLiveWire *w, int x0, int y0, int x1, int y1, int margin, float contrast,
                     float **points);

#endif
