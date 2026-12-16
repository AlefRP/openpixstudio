#ifndef PX_EDIT_STRUCTURE_H
#define PX_EDIT_STRUCTURE_H
#include "editor/editor.h"
/* 0 agrupar ativa, 1 desagrupar, 2 mover para grupo target, 3 sair do grupo. */
bool edit_group(Editor *ed, int operation, int target);
#endif
