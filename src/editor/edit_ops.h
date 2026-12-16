/*
 * edit_ops.h — operações de edição sobre o documento ativo.
 *
 * Cada função valida o que precisa (documento aberto, camada desbloqueada),
 * executa e grava UM estado no histórico com um rótulo em português. São o que
 * os comandos (commands.c) e os painéis da interface chamam.
 */
#ifndef PX_EDIT_OPS_H
#define PX_EDIT_OPS_H

#include "editor/editor.h"

/* histórico */
void edit_undo(Editor *ed);
void edit_redo(Editor *ed);
void edit_goto_state(Editor *ed, int index);

/* área de transferência e preenchimento */
void edit_copy(Editor *ed, bool cut);
/* Copia a imagem composta (todas as camadas visíveis) dentro da seleção; não muda o documento. */
void edit_copy_merged(Editor *ed);
/*
 * Põe na área de transferência uma imagem vinda de fora (outro programa). O
 * buffer segue o contrato de edit_insert.h e é copiado; não precisa de documento
 * aberto. false, com o motivo na barra de status, se o buffer for inválido.
 */
bool edit_clipboard_set(Editor *ed, const uint8_t *data, size_t length, size_t stride, int width, int height);
void edit_paste(Editor *ed);
void edit_fill(Editor *ed, bool with_background);
void edit_clear(Editor *ed);

/* imagem */
void edit_rotate(Editor *ed, int quarter_turns_cw);
void edit_flip(Editor *ed, bool horizontal);
void edit_crop_to_selection(Editor *ed);
void edit_crop_apply(Editor *ed);
void edit_crop_cancel(Editor *ed);
void edit_resize_image(Editor *ed, int width, int height, PxResample filter);
void edit_resize_canvas(Editor *ed, int width, int height, int anchor_x, int anchor_y);

/* camadas */
void edit_layer_new(Editor *ed);
void edit_layer_duplicate(Editor *ed);
void edit_layer_delete(Editor *ed);
void edit_layer_raise(Editor *ed);
void edit_layer_lower(Editor *ed);
void edit_layer_merge_down(Editor *ed);
void edit_flatten(Editor *ed);
void edit_layer_flip(Editor *ed, bool horizontal);
void edit_layer_select(Editor *ed, int index); /* não entra no histórico */
void edit_layer_set_visible(Editor *ed, int index, bool visible);
void edit_layer_set_locked(Editor *ed, int index, bool locked);
void edit_layer_set_blend(Editor *ed, int index, PxBlendMode mode);
/* Contínua (arrastar): grava no histórico só quando o mouse for solto. */
void edit_layer_set_opacity(Editor *ed, int index, float opacity);
void edit_layer_rename(Editor *ed, int index, const char *name);
void edit_nudge_layer(Editor *ed, int dx, int dy);

/* seleção */
void edit_select_all(Editor *ed);
void edit_deselect(Editor *ed);
void edit_invert_selection(Editor *ed);

/* ajustes/filtros sem parâmetros (os com parâmetros usam preview.h) */
void edit_apply_effect(Editor *ed, PxEffectKind kind);
/* Consulta de cores: aplica a tabela carregada (editor_lut_load) à camada ativa, com a
 * intensidade 0..1 e a seleção; um estado "Consulta de cores". */
bool edit_color_lookup(Editor *ed, float amount);

/* vista */
void edit_zoom(Editor *ed, int direction);
void edit_zoom_fit(Editor *ed);
void edit_zoom_actual(Editor *ed);

/* cores e pincel */
void edit_default_colors(Editor *ed);
void edit_swap_colors(Editor *ed);
void edit_resize_brush(Editor *ed, int direction);

#endif
