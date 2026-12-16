/* tool_gradient.c — Degradê: arrastar define início e fim. */
#include "editor/tools/tool_internal.h"

typedef struct GradientState {
    float x0, y0, x1, y1;
    float sx0, sy0;
    bool moved;
} GradientState;

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    if (!editor_require_unlocked(ed)) return false;
    GradientState *s = state;
    s->x0 = s->x1 = e->x;
    s->y0 = s->y1 = e->y;
    tool_snap_point(ed, &s->x0, &s->y0);
    s->sx0 = e->sx;
    s->sy0 = e->sy;
    s->moved = false;
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    GradientState *s = state;
    s->x1 = e->x;
    s->y1 = e->y;
    tool_snap_point(ed, &s->x1, &s->y1);
    s->moved = s->moved || tool_moved(s->sx0, s->sy0, e);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    GradientState *s = state;
    drag(ed, state, e);
    if (!s->moved) return;
    const ToolSettings *ts = &ed->ts;
    Session *ses = editor_session(ed);
    PxRect dirty;
    if (ts->gradient_stops.count >= 2) { /* paradas do editor de degradê (especificacao/19) */
        PxGradient g = ts->gradient_stops;
        if (ts->gradient_reverse) px_gradient_reverse(&g);
        if (px_draw_gradient_stops(ses->doc, s->x0, s->y0, s->x1, s->y1, ts->gradient_kind, &g,
                                   ts->gradient_opacity, &dirty))
            session_commit_area(ses, "Degradê", dirty);
        return;
    }
    PxColor8 start = ts->fg;
    PxColor8 end = ts->gradient_to_transparent ? px_rgba(ts->fg.r, ts->fg.g, ts->fg.b, 0) : ts->bg;
    if (ts->gradient_reverse) {
        PxColor8 swap = start;
        start = end;
        end = swap;
    }
    if (px_draw_gradient(ses->doc, s->x0, s->y0, s->x1, s->y1, ts->gradient_kind, start, end, ts->gradient_opacity,
                         &dirty))
        session_commit_area(ses, "Degradê", dirty);
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)ed;
    const GradientState *s = state;
    if (dragging) overlay_push(out, (Overlay){OVERLAY_LINE, s->x0, s->y0, s->x1, s->y1, NULL, 0});
}

const ToolOps tool_gradient_ops = {sizeof(GradientState), press, drag, release, NULL, overlay, NULL, NULL, NULL, NULL};
