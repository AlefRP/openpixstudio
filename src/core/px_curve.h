/*
 * px_curve.h — curva tonal definida por pontos de controle (ajuste Curvas).
 *
 * Entrada e saída vão de 0 a 1. A curva passa por todos os pontos e é
 * interpolada por um spline cúbico MONÓTONO (Fritsch–Carlson): entre dois
 * pontos ela nunca ultrapassa os valores deles, então não cria "ondas".
 */
#ifndef PX_CURVE_H
#define PX_CURVE_H

#include "px_base.h"

#define PX_CURVE_MAX_POINTS 16

typedef struct PxCurve {
    int count;                    /* 2..PX_CURVE_MAX_POINTS */
    float x[PX_CURVE_MAX_POINTS]; /* entrada, estritamente crescente */
    float y[PX_CURVE_MAX_POINTS]; /* saída */
} PxCurve;

/* Reta de (0, 0) a (1, 1): não altera a imagem. */
void px_curve_reset(PxCurve *c);
/* Define os pontos a partir de pares x, y (count pontos); ordena, limita a 0..1 e
 * descarta pontos com x repetido. Com menos de 2 pontos válidos vira a identidade. */
void px_curve_set(PxCurve *c, const float *xy, int count);
bool px_curve_is_identity(const PxCurve *c);
/* Valor da curva em x (0..1). */
float px_curve_eval(const PxCurve *c, float x);
/* Tabela de 256 entradas com a curva aplicada a cada valor de 8 bits. */
void px_curve_lut(const PxCurve *c, uint8_t lut[256]);

#endif
