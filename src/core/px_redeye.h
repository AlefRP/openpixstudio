/*
 * px_redeye.h — correção de olhos vermelhos (especificacao/19).
 *
 * Procura, dentro de `area`, a mancha vermelha mais forte e mais perto do centro,
 * troca o vermelho dela pela média do verde e do azul e escurece o resultado.
 * Age na camada ativa, ponderada pela seleção.
 */
#ifndef PX_REDEYE_H
#define PX_REDEYE_H

#include "px_document.h"

/*
 * pupil (0.01..1): quanto do vermelho conta como pupila (maior = limiar menor);
 * darken (0..1): quanto a pupila escurece. false, sem mudar nada, se a camada não
 * aceitar pixels ou se não houver vermelho na área.
 */
bool px_red_eye(PxDocument *d, PxRect area, float pupil, float darken, PxRect *dirty);

/* Quanto o pixel é vermelho: (R − max(G, B)) / 255 × alfa, 0..1. */
float px_redness(const uint8_t *rgba);

#endif
