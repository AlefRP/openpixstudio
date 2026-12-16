/*
 * preview.h — ajuste ou filtro com prévia ao vivo (usado pelo diálogo do efeito).
 *
 *   preview_begin  guarda os pixels originais da camada ativa
 *   (a interface edita ed->preview.fx e ed->preview.enabled)
 *   preview_update reaplica o efeito se os parâmetros mudaram (em blocos, ver preview.c)
 *   preview_step   define o limite de tempo das prévias (0 = tudo de uma vez) e calcula
 *                  os blocos pendentes até ele; true se ainda faltam blocos
 *   preview_commit grava um estado no histórico
 *   preview_cancel devolve os pixels originais
 */
#ifndef PX_PREVIEW_H
#define PX_PREVIEW_H

#include "editor/editor.h"

bool preview_begin(Editor *ed, PxEffectKind kind);
bool preview_adjustment_begin(Editor *ed, PxEffectKind kind, bool editing);
void preview_update(Editor *ed);
bool preview_step(Editor *ed, int budget_ms);
void preview_commit(Editor *ed);
void preview_cancel(Editor *ed);

#endif
