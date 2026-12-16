/* tool_navigate.c — Mão (mover a vista) e Zoom. Não alteram o documento. */
#include "editor/tools/tool_internal.h"

typedef struct HandState {
    float pan_x0, pan_y0;
    float sx0, sy0;
} HandState;

static bool hand_press(Editor *ed, void *state, const PointerEvent *e) {
    HandState *s = state;
    const View *v = &editor_session(ed)->view;
    s->pan_x0 = v->pan_x;
    s->pan_y0 = v->pan_y;
    s->sx0 = e->sx;
    s->sy0 = e->sy;
    return true;
}

static void hand_drag(Editor *ed, void *state, const PointerEvent *e) {
    const HandState *s = state;
    View *v = &editor_session(ed)->view;
    v->pan_x = s->pan_x0 + (e->sx - s->sx0);
    v->pan_y = s->pan_y0 + (e->sy - s->sy0);
}

const ToolOps tool_hand_ops = {sizeof(HandState), hand_press, hand_drag, NULL, NULL, NULL, NULL, NULL, NULL, NULL};

static bool zoom_press(Editor *ed, void *state, const PointerEvent *e) {
    (void)state;
    view_zoom_step(&editor_session(ed)->view, (e->mods & ED_MOD_ALT) ? -1 : 1, e->sx, e->sy);
    return false;
}

const ToolOps tool_zoom_ops = {0, zoom_press, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
