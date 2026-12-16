/*
 * edit_fill.h — Editar > Preencher e Editar > Contornar na camada ativa
 * (especificacao/16-interacao-basica.md).
 *
 * As duas escrevem pixels: a camada precisa aceitar pixels (camada comum, sem
 * bloqueio próprio nem herdado do grupo) e cada chamada grava UM estado no
 * histórico. Devolvem false, com o motivo na barra de status e sem alterar o
 * documento, quando a operação não se aplica.
 */
#ifndef PX_EDIT_FILL_H
#define PX_EDIT_FILL_H

#include "editor/editor.h"

#define EDIT_STROKE_MAX_WIDTH 250.0f

/* Preenche a seleção (ou a camada inteira) com options->color. `ignore_selection` é ignorado aqui. */
bool edit_fill_options(Editor *ed, const PxFillOptions *options);

/*
 * Traça o contorno da seleção com `width` pixels (1 a 250), por dentro, centrado
 * ou por fora dela. O traço pode sair da seleção; a cor entra conforme `options`.
 */
bool edit_stroke_selection(Editor *ed, const PxFillOptions *options, float width, PxStrokePosition position);

#endif
