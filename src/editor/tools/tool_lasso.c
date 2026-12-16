/* tool_lasso.c — Laço: seleção pelo contorno desenhado à mão. */
#include "editor/tools/tool_internal.h"

#include <math.h>
#include <stdlib.h>

typedef struct LassoState {
    PxSelOp op;
    float *points; /* x0, y0, x1, y1, ... em coordenadas da imagem */
    int count, cap;
    float sx0, sy0;
    bool moved;
} LassoState;

static void add_point(LassoState *s, float x, float y) {
    if (s->count == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 256;
        s->points = px_realloc(s->points, (size_t)s->cap * 2u * sizeof(float));
    }
    s->points[s->count * 2] = x;
    s->points[s->count * 2 + 1] = y;
    s->count++;
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    LassoState *s = state;
    s->op = tool_selection_op(ed, e->mods);
    s->count = 0;
    s->sx0 = e->sx;
    s->sy0 = e->sy;
    s->moved = false;
    add_point(s, e->x, e->y);
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    LassoState *s = state;
    s->moved = s->moved || tool_moved(s->sx0, s->sy0, e);
    /* um ponto por pixel de tela é suficiente */
    float min_step = 1.0f / editor_session(ed)->view.zoom;
    float lx = s->points[(s->count - 1) * 2], ly = s->points[(s->count - 1) * 2 + 1];
    if (fabsf(e->x - lx) >= min_step || fabsf(e->y - ly) >= min_step) add_point(s, e->x, e->y);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    LassoState *s = state;
    drag(ed, state, e);
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    if (s->moved && s->count >= 3) {
        PxMask *m = px_mask_new(d->width, d->height);
        px_mask_fill_polygon(m, s->points, s->count);
        px_doc_apply_selection(d, m, s->op);
        session_commit(ses, "Laço");
    } else if (s->op == PX_SEL_REPLACE && d->selection) {
        px_doc_deselect(d);
        session_commit(ses, "Desmarcar");
    }
    s->count = 0;
}

static void cancel(Editor *ed, void *state) {
    (void)ed;
    ((LassoState *)state)->count = 0;
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)ed;
    const LassoState *s = state;
    if (dragging && s->count > 1) overlay_push(out, (Overlay){OVERLAY_PATH, 0, 0, 0, 0, s->points, s->count});
}

static void destroy(void *state) { free(((LassoState *)state)->points); }

const ToolOps tool_lasso_ops = {sizeof(LassoState), press, drag, release, cancel, overlay, destroy, NULL, NULL, NULL};
