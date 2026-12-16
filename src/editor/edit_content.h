/*
 * edit_content.h — preenchimento e escala sensíveis ao conteúdo (especificacao/24).
 *
 * As duas escrevem pixels da camada ativa (camada comum, sem bloqueio próprio
 * nem herdado), gravam UM estado no histórico e, quando não se aplicam, devolvem
 * false com o motivo na barra de status sem alterar o documento.
 */
#ifndef PX_EDIT_CONTENT_H
#define PX_EDIT_CONTENT_H

#include "editor/editor.h"

#define EDIT_CONTENT_FILL_MAX_AREA (4096 * 4096) /* janela de trabalho (buraco + entorno) */

/*
 * Refaz o que está selecionado com retalhos do resto da camada, tirados de uma
 * janela em volta da seleção (margem = o maior lado da seleção, 48 a 512 px).
 * Seleção suave mistura o resultado pelo peso.
 */
bool edit_content_aware_fill(Editor *ed);

/*
 * O conteúdo da camada ativa (retângulo dos pixels com alfa) passa a ter
 * `width` × `height`, com o mesmo centro, tirando ou duplicando costuras. Com
 * `protect_selection`, a seleção marca o que as costuras devem evitar.
 * Até o dobro por vez; camada com máscara recusa (aplique ou remova antes).
 */
bool edit_content_aware_scale(Editor *ed, int width, int height, bool protect_selection);

#endif
