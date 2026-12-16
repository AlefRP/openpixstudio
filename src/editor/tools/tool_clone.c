/* Tool interaction only. The reusable C brush engine samples immutable pixels. */
#include "editor/tools/tool_internal.h"
#include "core/px_clone.h"

#include <math.h>

typedef struct CloneState {
    PxCloneStroke stroke;
    uint32_t session_id, layer_id;
    bool has_source, has_offset;
    int source_x, source_y, offset_x, offset_y;
    PxRect changed_area;
} CloneState;

static bool source_matches(const CloneState *s, const Session *session) {
    return s->has_source && s->session_id == session->id &&
           s->layer_id == session->doc->layers[session->doc->active].id;
}

static void paint_to(Editor *ed, CloneState *s, float x, float y) {
    Session *session = editor_session(ed);
    px_clone_to(&s->stroke, session->doc, x, y);
    PxRect dirty = px_clone_take_dirty(&s->stroke);
    s->changed_area = px_rect_union(s->changed_area, dirty);
    if (!px_rect_is_empty(dirty)) session_invalidate(session, dirty);
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    CloneState *s = state;
    Session *session = editor_session(ed);
    PxDocument *doc = session->doc;
    if (!isfinite(e->x) || !isfinite(e->y)) return false;
    if (e->mods & ED_MOD_ALT) {
        if (e->x < 0 || e->y < 0 || e->x >= doc->width || e->y >= doc->height) return false;
        s->session_id = session->id;
        s->layer_id = doc->layers[doc->active].id;
        s->source_x = (int)floorf(e->x);
        s->source_y = (int)floorf(e->y);
        s->has_source = true;
        s->has_offset = false;
        editor_status(ed, "Origem do carimbo definida. Arraste para clonar na camada ativa.");
        return false;
    }
    if (!source_matches(s, session)) {
        s->has_source = s->has_offset = false;
        editor_status(ed, "Carimbo: use Alt+clique para definir a origem nesta camada.");
        return false;
    }
    if (e->x < 0 || e->y < 0 || e->x >= doc->width || e->y >= doc->height) return false;
    if (!editor_require_unlocked(ed)) return false;
    if (!s->has_offset) {
        s->offset_x = s->source_x - (int)floorf(e->x);
        s->offset_y = s->source_y - (int)floorf(e->y);
        s->has_offset = true;
    }
    if (!px_clone_begin(&s->stroke, doc, &ed->ts.clone, s->offset_x, s->offset_y)) return false;
    s->changed_area = px_rect(0, 0, 0, 0);
    paint_to(ed, s, e->x, e->y);
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) { paint_to(ed, state, e->x, e->y); }

static void finish(Editor *ed, CloneState *s) {
    bool changed = px_clone_changed(&s->stroke);
    px_clone_end(&s->stroke);
    if (changed) session_commit_area(editor_session(ed), "Carimbo", s->changed_area);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    CloneState *s = state;
    paint_to(ed, s, e->x, e->y);
    finish(ed, s);
}

/* Match ordinary painting: interruption commits the pixels already painted. */
static void cancel(Editor *ed, void *state) { finish(ed, state); }
static void destroy(void *state) { px_clone_end(&((CloneState *)state)->stroke); }

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)dragging;
    const CloneState *s = state;
    if (!ed->hovering) return;
    overlay_push(out, (Overlay){OVERLAY_BRUSH, ed->hover_x, ed->hover_y, ed->ts.clone.size * 0.5f, 0, NULL, 0});
    if (source_matches(s, editor_session(ed))) {
        float x = s->has_offset ? ed->hover_x + s->offset_x : (float)s->source_x + 0.5f;
        float y = s->has_offset ? ed->hover_y + s->offset_y : (float)s->source_y + 0.5f;
        float radius = 5.0f / editor_session(ed)->view.zoom;
        overlay_push(out, (Overlay){OVERLAY_LINE, x - radius, y, x + radius, y, NULL, 0});
        overlay_push(out, (Overlay){OVERLAY_LINE, x, y - radius, x, y + radius, NULL, 0});
    }
}

const ToolOps tool_clone_ops = {sizeof(CloneState), press, drag, release, cancel, overlay, destroy, NULL, NULL, NULL};
