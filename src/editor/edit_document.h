/*
 * edit_document.h — o que o documento guarda além das camadas: guias e canais
 * alfa, e os modos da sessão que decidem onde o pincel pinta (máscara rápida e
 * máscara de camada como alvo). Ver especificacao/17-camadas-e-documento.md.
 *
 * Guias e canais entram no histórico (UM estado por chamada). Os modos da sessão
 * não: só os traços feitos neles entram.
 * Falhas devolvem false com o motivo na barra de status e não alteram nada.
 */
#ifndef PX_EDIT_DOCUMENT_H
#define PX_EDIT_DOCUMENT_H

#include "editor/editor.h"

/* ---- guias ---- */
bool edit_guide_add(Editor *ed, bool vertical, float position);
bool edit_guide_move(Editor *ed, int index, float position);
bool edit_guide_remove(Editor *ed, int index);
bool edit_guides_clear(Editor *ed);

/* ---- canais alfa (Salvar seleção / Carregar seleção) ---- */

/*
 * Guarda a seleção atual. index < 0 cria um canal (nome vazio = "Alfa N");
 * index >= 0 combina a seleção com esse canal: PX_SEL_REPLACE troca o conteúdo,
 * ADD/SUBTRACT/INTERSECT combinam.
 */
bool edit_channel_save(Editor *ed, int index, PxSelOp op, const char *name);
/* Carrega um canal como seleção, combinando com a atual; invert usa o negativo do canal. */
bool edit_channel_load(Editor *ed, int index, PxSelOp op, bool invert);
bool edit_channel_delete(Editor *ed, int index);
bool edit_channel_rename(Editor *ed, int index, const char *name);

/* ---- onde o pincel pinta ---- */

/* Máscara rápida: pincel, lápis e borracha editam a seleção, mostrada em vermelho. */
bool edit_quick_mask(Editor *ed, bool on);
/* SESSION_TARGET_MASK exige que a camada ativa tenha máscara. */
bool edit_paint_target(Editor *ed, SessionPaintTarget target);
/* Alvo que vale agora: volta aos pixels quando a camada ativa não tem máscara. */
SessionPaintTarget edit_effective_paint_target(const Editor *ed);

#endif
