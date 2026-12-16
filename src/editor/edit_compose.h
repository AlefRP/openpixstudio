/*
 * edit_compose.h — máscara de recorte e camadas de preenchimento
 * (especificacao/17-camadas-e-documento.md).
 *
 * Cada função valida, executa e grava UM estado no histórico. Devolvem false,
 * com o motivo na barra de status e sem alterar o documento, quando a operação
 * não se aplica (gesto ou prévia em andamento, camada bloqueada, nada muda).
 */
#ifndef PX_EDIT_COMPOSE_H
#define PX_EDIT_COMPOSE_H

#include "core/px_fill.h"
#include "editor/editor.h"

/*
 * Recorta a camada `index` pela camada de base abaixo dela (clipped = true) ou
 * solta o recorte. Soltar uma camada no meio de um grupo de recorte solta
 * também as recortadas acima dela.
 */
bool edit_layer_set_clipped(Editor *ed, int index, bool clipped);

/* Nova camada de preenchimento acima da ativa; havendo seleção, ela vira a máscara. */
bool edit_fill_layer_add(Editor *ed, const PxFillSpec *spec);
/* Troca a especificação de uma camada de preenchimento. */
bool edit_fill_layer_set(Editor *ed, int index, const PxFillSpec *spec);

#endif
