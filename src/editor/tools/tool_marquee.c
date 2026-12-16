/* tool_marquee.c — Letreiros retangular e elíptico (a forma vem de ed->drag_tool). */
#include "editor/tools/tool_internal.h"

typedef struct MarqueeState {
    PxSelOp op;
    float x0, y0, x1, y1; /* imagem */
    float sx0, sy0;       /* tela, para saber se houve arrasto */
    bool moved;
} MarqueeState;

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    MarqueeState *s = state;
    s->op = tool_selection_op(ed, e->mods);
    s->x0 = s->x1 = e->x;
    s->y0 = s->y1 = e->y;
    tool_snap_point(ed, &s->x0, &s->y0);
    s->sx0 = e->sx;
    s->sy0 = e->sy;
    s->moved = false;
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    MarqueeState *s = state;
    s->x1 = e->x;
    s->y1 = e->y;
    tool_snap_point(ed, &s->x1, &s->y1);
    s->moved = s->moved || tool_moved(s->sx0, s->sy0, e);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    MarqueeState *s = state;
    drag(ed, state, e);
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    PxRect r = tool_rect(s->x0, s->y0, s->x1, s->y1);
    if (!s->moved || r.w < 1 || r.h < 1) {
        /* clique simples no modo "nova": desmarca */
        if (s->op == PX_SEL_REPLACE && d->selection) {
            px_doc_deselect(d);
            session_commit(ses, "Desmarcar");
        }
        return;
    }
    bool ellipse = ed->drag_tool == TOOL_MARQUEE_ELLIPSE;
    PxMask *m = px_mask_new(d->width, d->height);
    if (ellipse) px_mask_fill_ellipse(m, r);
    else px_mask_fill_rect(m, r);
    px_doc_apply_selection(d, m, s->op);
    session_commit(ses, tool_info(ed->drag_tool)->name);
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    const MarqueeState *s = state;
    if (!dragging) return;
    PxRect r = tool_rect(s->x0, s->y0, s->x1, s->y1);
    OverlayKind kind = ed->drag_tool == TOOL_MARQUEE_ELLIPSE ? OVERLAY_ELLIPSE : OVERLAY_RECT;
    overlay_push(out, (Overlay){kind, (float)r.x, (float)r.y, (float)(r.x + r.w), (float)(r.y + r.h), NULL, 0});
}

const ToolOps tool_marquee_ops = {sizeof(MarqueeState), press, drag, release, NULL, overlay, NULL, NULL, NULL, NULL};
