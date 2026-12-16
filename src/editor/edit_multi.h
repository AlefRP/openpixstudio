/*
 * edit_multi.h — várias camadas de uma vez (especificacao/21): escolher camadas
 * além da ativa, vincular, alinhar entre elas, distribuir e excluir juntas.
 *
 * A escolha mora na sessão (ids, não índices) e não entra no histórico; a camada
 * ativa sempre conta como escolhida. Cada operação que muda o documento grava UM
 * estado; quando não há o que mudar, devolve false com o motivo na barra de status.
 */
#ifndef PX_EDIT_MULTI_H
#define PX_EDIT_MULTI_H

#include "editor/edit_arrange.h"
#include "editor/editor.h"

typedef enum EdPick {
    ED_PICK_ONLY,   /* só esta (vira a ativa) */
    ED_PICK_TOGGLE, /* Ctrl+clique: entra ou sai da escolha */
    ED_PICK_RANGE,  /* Shift+clique: da ativa até esta, na ordem da pilha */
    ED_PICK_COUNT
} EdPick;

bool edit_layer_pick(Editor *ed, int index, EdPick how);
/* A camada está escolhida (a ativa sempre está)? */
bool edit_layer_is_picked(const Session *s, int index);
/* Índices escolhidos em ordem crescente (inclui a ativa); devolve quantos (≤ max). */
int edit_picked(const Session *s, int *out, int max);

/* Vincula as escolhidas (≥ 2) num vínculo novo, ou desfaz o vínculo delas. */
bool edit_layers_link(Editor *ed, bool link);
/* Alinha as escolhidas (≥ 2, com pixels) à caixa que as contém. */
bool edit_layers_align(Editor *ed, EdAlign how);
/* Distribui as escolhidas (≥ 3, com pixels) por igual entre as das pontas, pela borda ou centro pedido. */
bool edit_layers_distribute(Editor *ed, EdAlign how);
/* Exclui as escolhidas que não estão bloqueadas (sempre sobra uma camada no documento). */
bool edit_layers_delete(Editor *ed);
/* O que o Mover desloca junto: escolhidas + vinculadas a elas, só camadas de pixels
 * sem bloqueio; a ativa vem primeiro (é ela que encaixa nas guias). */
int edit_move_set(const Session *s, int *out, int max);
/* Setas: desloca o conjunto do Mover; um estado, nenhum se nada mudou. */
bool edit_layers_nudge(Editor *ed, int dx, int dy);

#endif
