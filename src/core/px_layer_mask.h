/*
 * px_layer_mask.h — máscara de camada (especificacao/15-mascara-texto-e-efeitos.md).
 *
 * A máscara é uma imagem em tons de cinza presa à camada: branco mostra, preto
 * esconde, cinza deixa passar em parte. Os pixels da camada não são apagados —
 * basta pintar de branco para tê-los de volta.
 *
 * As funções devolvem false (e não alteram nada) quando a operação não se
 * aplica: índice inválido, camada bloqueada, máscara que já existe ou não existe.
 */
#ifndef PX_LAYER_MASK_H
#define PX_LAYER_MASK_H

#include "px_document.h"

typedef enum PxMaskInit {
    PX_MASK_REVEAL_ALL,    /* branca: mostra a camada inteira */
    PX_MASK_HIDE_ALL,      /* preta: esconde a camada inteira */
    PX_MASK_FROM_SELECTION /* mostra só o que está selecionado */
} PxMaskInit;

/* Cria a máscara. A camada cresce para cobrir o documento, para que a máscara também cubra. */
bool px_layer_mask_add(PxDocument *d, int index, PxMaskInit init);
/* Descarta a máscara; os pixels da camada voltam a aparecer inteiros. */
bool px_layer_mask_remove(PxDocument *d, int index);
/* Grava a máscara no alfa dos pixels e a remove. Não vale para camadas geradas. */
bool px_layer_mask_apply(PxDocument *d, int index);
bool px_layer_mask_invert(PxDocument *d, int index);
/* Preenche a máscara com um valor, respeitando a seleção. *dirty recebe a área alterada. */
bool px_layer_mask_fill(PxDocument *d, int index, uint8_t value, PxRect *dirty);

/* Prepara para pintar na máscara: cobre o documento e garante que ela seja exclusiva. */
bool px_doc_prepare_mask_edit(PxDocument *d, int index);

/* A máscara como seleção do documento (nova máscara do tamanho do documento); NULL se não houver. */
PxMask *px_layer_mask_as_selection(const PxDocument *d, int index);

#endif
