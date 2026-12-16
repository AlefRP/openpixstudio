/*
 * edit_style.h — estilos de camada (especificacao/23).
 *
 * Como no resto do editor: cada operação valida e grava UM estado no histórico;
 * falha validada deixa o documento como estava, com o motivo na barra de status.
 * A edição pelo diálogo usa a prévia: a camada mostra o estilo novo sem histórico
 * e edit_layer_style_end grava (um estado) ou devolve o estilo de antes.
 */
#ifndef PX_EDIT_STYLE_H
#define PX_EDIT_STYLE_H

#include "editor/editor.h"

/* Troca o estilo da camada (NULL ou nada ligado = limpar). */
bool edit_layer_style_set(Editor *ed, int index, const PxLayerStyle *style);
/* Mostra `style` na camada sem histórico; a primeira chamada guarda o estilo de antes. */
bool edit_layer_style_preview(Editor *ed, int index, const PxLayerStyle *style);
/* Fecha a prévia: grava um estado (se mudou) ou volta ao estilo de antes. */
bool edit_layer_style_end(Editor *ed, bool commit);
/* Rasteriza o estilo nos pixels da camada (px_doc_bake_style). */
bool edit_layer_style_bake(Editor *ed, int index);

#endif
