/* tool_eyedropper.c — Conta-gotas: pega a cor sob o cursor (Alt: cor de fundo). */
#include "core/px_composite.h"
#include "editor/tools/tool_internal.h"

#include <math.h>

static void pick(Editor *ed, const PointerEvent *e) {
    const PxDocument *d = editor_session(ed)->doc;
    PxColor8 c = px_doc_sample(d, (int)floorf(e->x), (int)floorf(e->y), ed->ts.eyedropper_all_layers);
    if (c.a == 0) return; /* pixel transparente não muda a cor */
    c.a = 255;
    if (e->mods & ED_MOD_ALT) ed->ts.bg = c;
    else ed->ts.fg = c;
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    (void)state;
    pick(ed, e);
    return true; /* arrastar continua amostrando */
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    (void)state;
    pick(ed, e);
}

const ToolOps tool_eyedropper_ops = {0, press, drag, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
