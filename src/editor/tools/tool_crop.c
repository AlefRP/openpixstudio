/*
 * tool_crop.c — Corte: define o retângulo a manter. O corte em si é aplicado pelo
 * comando "Aplicar corte" (Enter) — ver edit_crop_apply().
 */
#include "editor/tools/tool_internal.h"

typedef struct CropToolState {
    float x0, y0;
} CropToolState;

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    CropToolState *s = state;
    s->x0 = e->x;
    s->y0 = e->y;
    tool_snap_point(ed, &s->x0, &s->y0);
    ed->crop.active = true;
    ed->crop.rect = tool_rect(s->x0, s->y0, s->x0, s->y0);
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    CropToolState *s = state;
    float x = e->x, y = e->y;
    tool_snap_point(ed, &x, &y);
    ed->crop.rect = tool_rect(s->x0, s->y0, x, y);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    drag(ed, state, e);
    if (ed->crop.rect.w < 2 || ed->crop.rect.h < 2) {
        ed->crop.active = false;
        return;
    }
    editor_status(ed, "Corte: %d × %d px. Enter aplica, Esc cancela.", ed->crop.rect.w, ed->crop.rect.h);
}

static void cancel(Editor *ed, void *state) {
    (void)state;
    ed->crop.active = false;
}

const ToolOps tool_crop_ops = {sizeof(CropToolState), press, drag, release, cancel, NULL, NULL, NULL, NULL, NULL};
