/*
 * px_transform.h — escala e rotação de um raster (especificacao/12).
 *
 * Geometria pura: não conhece documento, histórico nem interface.
 *   - Ângulos positivos giram no sentido horário (na imagem, y cresce para baixo).
 *   - Escalas precisam ser finitas e positivas.
 *   - O resultado tem o menor tamanho inteiro que contém a imagem transformada.
 *   - O retângulo devolvido é relativo ao canto do raster original e mantém o
 *     centro no lugar (meio pixel de diferença é arredondado para baixo).
 *   - Pixels continuam com alfa não pré-multiplicado; a interpolação é feita
 *     com alfa pré-multiplicado, para não criar halos na borda transparente.
 */
#ifndef PX_TRANSFORM_H
#define PX_TRANSFORM_H

#include "px_mask.h"
#include "px_raster.h"

typedef struct PxTransform {
    double scale_x, scale_y;
    double degrees_clockwise;
} PxTransform;

typedef enum PxTransformResult {
    PX_TRANSFORM_OK,
    PX_TRANSFORM_INVALID,   /* parâmetros fora das regras acima */
    PX_TRANSFORM_TOO_LARGE, /* o resultado passaria de PX_MAX_DIM */
    PX_TRANSFORM_NO_MEMORY
} PxTransformResult;

typedef enum PxTransformQuality {
    PX_TRANSFORM_FAST,  /* vizinho mais próximo: para a prévia enquanto se arrasta */
    PX_TRANSFORM_SMOOTH /* bilinear: para o resultado final */
} PxTransformQuality;

/* Tamanho e posição do resultado, sem alocar nada. Em caso de erro, *out fica vazio. */
PxTransformResult px_transform_bounds(int width, int height, const PxTransform *transform, PxRect *out);

/*
 * Em caso de sucesso, *out recebe uma referência (libere com px_raster_release).
 * A transformação identidade devolve o próprio src com a contagem incrementada.
 * Em caso de erro, *out é NULL e src não muda. Fora de src é transparente.
 */
PxTransformResult px_raster_transform(const PxRaster *src, const PxTransform *transform, PxTransformQuality quality,
                                      PxRaster **out);

/* O mesmo para uma máscara; fora dela o valor é `outside`. */
PxTransformResult px_mask_transform(const PxMask *src, const PxTransform *transform, uint8_t outside, PxMask **out);

/*
 * Transformação projetiva (especificacao/17): os quatro cantos do raster vão para
 * os quatro pontos do quadrilátero, em qualquer sistema de coordenadas (o editor
 * usa o do documento). Inclinar, distorcer e perspectiva são casos dela.
 *
 * Ordem dos cantos: superior esquerdo, superior direito, inferior direito,
 * inferior esquerdo (x0, y0, x1, y1, x2, y2, x3, y3). O quadrilátero precisa ser
 * convexo, sem lados nulos, com coordenadas finitas; bounds recebe o retângulo
 * inteiro que o contém, com lados até PX_MAX_DIM.
 */
typedef struct PxQuad {
    double x[4], y[4];
} PxQuad;

PxTransformResult px_quad_bounds(const PxQuad *quad, PxRect *bounds);
/* Homografia do quadrado unitário (u, v) para o quadrilátero, m em linhas de 3:
 * (X, Y) = (m0 u + m1 v + m2, m3 u + m4 v + m5) / (m6 u + m7 v + m8). false se degenerado. */
bool px_quad_homography(const PxQuad *quad, double m[9]);
/* *out cobre *bounds; fora do quadrilátero é transparente. Erro: *out é NULL e nada muda. */
PxTransformResult px_raster_warp(const PxRaster *src, const PxQuad *quad, PxTransformQuality quality,
                                 PxRaster **out, PxRect *bounds);
/* O mesmo para uma máscara; fora do quadrilátero o valor é `outside`. */
PxTransformResult px_mask_warp(const PxMask *src, const PxQuad *quad, uint8_t outside, PxMask **out,
                               PxRect *bounds);

#endif
