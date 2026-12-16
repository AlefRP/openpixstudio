/*
 * edit_layer_mask.h — máscara da camada ativa, camadas geradas e mesclagem das
 * visíveis (especificacao/15-mascara-texto-e-efeitos.md).
 *
 * Cada função valida, executa e grava UM estado no histórico. Devolvem false,
 * com um aviso na barra de status, quando a operação não se aplica.
 */
#ifndef PX_EDIT_LAYER_MASK_H
#define PX_EDIT_LAYER_MASK_H

#include "core/px_layer_mask.h"
#include "editor/editor.h"

/* ---- máscara da camada ativa ---- */

bool edit_layer_mask_add(Editor *ed, PxMaskInit init);
/* Descarta a máscara: a camada volta a aparecer inteira. */
bool edit_layer_mask_remove(Editor *ed);
/* Grava a máscara no alfa dos pixels e a remove. */
bool edit_layer_mask_apply(Editor *ed);
bool edit_layer_mask_invert(Editor *ed);
/* Liga ou desliga a máscara sem apagá-la. */
bool edit_layer_mask_set_enabled(Editor *ed, bool enabled);
/* Preenche a máscara (0 = esconde, 255 = mostra), respeitando a seleção. */
bool edit_layer_mask_fill(Editor *ed, uint8_t value);
/* A máscara vira a seleção do documento. */
bool edit_layer_mask_to_selection(Editor *ed);

/* ---- camadas ---- */

/* Junta as camadas visíveis numa só; as ocultas ficam como estão. */
bool edit_layer_merge_visible(Editor *ed);
/* Camada gerada (texto), de preenchimento ou objeto inteligente vira camada comum de pixels. */
bool edit_layer_rasterize(Editor *ed);

#endif
