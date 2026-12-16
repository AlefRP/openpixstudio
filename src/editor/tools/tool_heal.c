/*
 * tool_heal.c — Recuperação para manchas e Pincel de recuperação (especificacao/18).
 *
 * O traço usa o motor do pincel: a recuperação para manchas só marca a área
 * (PX_PAINT_MARK) e o pincel de recuperação mostra a amostra como o carimbo
 * (PX_PAINT_CLONE). Ao soltar, px_stroke_heal recompõe a área com os tons da
 * borda. Um traço que não muda nada devolve a camada como era e não grava estado.
 */
#include "core/px_heal.h"
#include "editor/tools/tool_internal.h"

#include <math.h>

typedef struct HealState {
    PxStroke stroke;
    PxRaster *original;
    PxMask *original_mask;
    int original_x, original_y;
    /* pincel de recuperação: origem como a do carimbo (especificacao/14) */
    uint32_t session_id, layer_id;
    bool has_source, has_offset;
    int source_x, source_y, offset_x, offset_y;
} HealState;

static void release_original(HealState *s) {
    px_raster_release(s->original);
    px_mask_release(s->original_mask);
    s->original = NULL;
    s->original_mask = NULL;
}

static bool begin(Editor *ed, HealState *s, PxPaintMode mode) {
    if (!tool_pixels_only(ed)) return false;
    Session *ses = editor_session(ed);
    PxLayer *l = px_doc_active_layer(ses->doc);
    s->original = px_raster_retain(l->pixels);
    s->original_mask = px_mask_retain(l->mask);
    s->original_x = l->x;
    s->original_y = l->y;
    const PxBrush *brush = editor_brush(ed, ed->drag_tool);
    if (!px_stroke_begin_ex(&s->stroke, ses->doc, brush, mode, px_rgba(0, 0, 0, 0), NULL)) {
        release_original(s);
        return false;
    }
    px_stroke_set_lag(&s->stroke, tool_smoothing_radius(ed, brush));
    return true;
}

static void paint_to(Editor *ed, HealState *s, const PointerEvent *e) {
    Session *ses = editor_session(ed);
    px_stroke_to_pressure(&s->stroke, ses->doc, e->x, e->y, e->pressure);
    session_invalidate(ses, px_stroke_take_dirty(&s->stroke));
}

static void finish(Editor *ed, HealState *s) {
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    px_stroke_catch_up(&s->stroke, d);
    const PxRect touched = s->stroke.touched;
    const bool too_big = (size_t)touched.w * (size_t)touched.h > PX_HEAL_MAX_PIXELS;
    px_stroke_heal(&s->stroke, d);
    PxRect area = px_rect_union(px_stroke_take_dirty(&s->stroke), s->stroke.touched);
    const bool changed = s->stroke.changed;
    if (!changed) {
        PxLayer *l = &d->layers[s->stroke.layer];
        px_layer_set_content(l, s->original, s->original_mask, s->original_x, s->original_y);
        s->original = NULL;
        s->original_mask = NULL;
    }
    px_stroke_end(&s->stroke);
    release_original(s);
    if (changed) {
        session_commit_area(ses, tool_info(ed->drag_tool)->name, area);
    } else {
        session_invalidate(ses, area);
        if (too_big) editor_status(ed, "Área grande demais para recuperar de uma vez; use traços menores.");
    }
}

static void drag(Editor *ed, void *state, const PointerEvent *e) { paint_to(ed, state, e); }

static void release(Editor *ed, void *state, const PointerEvent *e) {
    paint_to(ed, state, e);
    finish(ed, state);
}

/* Interrompido: recupera o que já foi pintado, como os outros pincéis. */
static void cancel(Editor *ed, void *state) { finish(ed, state); }

static void destroy(void *state) {
    HealState *s = state;
    if (s->stroke.active) px_stroke_end(&s->stroke);
    release_original(s);
}

static void brush_overlay(const Editor *ed, OverlayList *out) {
    const PxBrush *b = tool_brush(ed, ed->dragging ? ed->drag_tool : ed->tool);
    overlay_push(out, (Overlay){OVERLAY_BRUSH, ed->hover_x, ed->hover_y, b->size * 0.5f, 0, NULL, 0});
}

/* ---- Recuperação para manchas ---- */

static bool spot_press(Editor *ed, void *state, const PointerEvent *e) {
    HealState *s = state;
    if (!isfinite(e->x) || !isfinite(e->y) || !begin(ed, s, PX_PAINT_MARK)) return false;
    paint_to(ed, s, e);
    return true;
}

static void spot_overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)state;
    (void)dragging;
    if (ed->hovering) brush_overlay(ed, out);
}

const ToolOps tool_spot_heal_ops = {sizeof(HealState), spot_press, drag, release, cancel, spot_overlay, destroy,
                                    NULL, NULL, NULL};

/* ---- Pincel de recuperação ---- */

static bool source_matches(const HealState *s, const Session *session) {
    return s->has_source && s->session_id == session->id &&
           s->layer_id == session->doc->layers[session->doc->active].id;
}

static bool heal_press(Editor *ed, void *state, const PointerEvent *e) {
    HealState *s = state;
    Session *session = editor_session(ed);
    PxDocument *doc = session->doc;
    if (!isfinite(e->x) || !isfinite(e->y)) return false;
    const bool in_doc = e->x >= 0 && e->y >= 0 && e->x < doc->width && e->y < doc->height;
    if (e->mods & ED_MOD_ALT) {
        if (!in_doc) return false;
        s->session_id = session->id;
        s->layer_id = doc->layers[doc->active].id;
        s->source_x = (int)floorf(e->x);
        s->source_y = (int)floorf(e->y);
        s->has_source = true;
        s->has_offset = false;
        editor_status(ed, "Origem da recuperação definida. Pinte sobre a área a recuperar.");
        return false;
    }
    if (!source_matches(s, session)) {
        s->has_source = s->has_offset = false;
        editor_status(ed, "Pincel de recuperação: use Alt+clique para definir a origem nesta camada.");
        return false;
    }
    if (!in_doc) return false;
    const int offset_x = s->has_offset ? s->offset_x : s->source_x - (int)floorf(e->x);
    const int offset_y = s->has_offset ? s->offset_y : s->source_y - (int)floorf(e->y);
    if (!begin(ed, s, PX_PAINT_CLONE)) return false;
    s->offset_x = offset_x;
    s->offset_y = offset_y;
    s->has_offset = true; /* alinhado: os próximos traços mantêm o deslocamento */
    s->stroke.sample_dx = offset_x;
    s->stroke.sample_dy = offset_y;
    paint_to(ed, s, e);
    return true;
}

static void heal_overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)dragging;
    const HealState *s = state;
    if (!ed->hovering) return;
    brush_overlay(ed, out);
    if (source_matches(s, editor_session(ed))) {
        float x = s->has_offset ? ed->hover_x + (float)s->offset_x : (float)s->source_x + 0.5f;
        float y = s->has_offset ? ed->hover_y + (float)s->offset_y : (float)s->source_y + 0.5f;
        float radius = 5.0f / editor_session(ed)->view.zoom;
        overlay_push(out, (Overlay){OVERLAY_LINE, x - radius, y, x + radius, y, NULL, 0});
        overlay_push(out, (Overlay){OVERLAY_LINE, x, y - radius, x, y + radius, NULL, 0});
    }
}

const ToolOps tool_heal_ops = {sizeof(HealState), heal_press, drag, release, cancel, heal_overlay, destroy, NULL,
                               NULL, NULL};
