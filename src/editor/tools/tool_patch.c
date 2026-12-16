/*
 * tool_patch.c — Correção (especificacao/18): com uma seleção feita, arraste-a
 * a partir de dentro até uma área boa; ao soltar, a área selecionada recebe
 * aquela amostra com os tons ajustados às bordas (px_patch_selection).
 */
#include "core/px_heal.h"
#include "editor/tools/tool_internal.h"

#include <math.h>

typedef struct PatchState {
    float x0, y0, x1, y1;
    PxRect bounds; /* limites da seleção no começo do arraste, para a prévia */
} PatchState;

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    PatchState *s = state;
    PxDocument *d = editor_session(ed)->doc;
    if (!isfinite(e->x) || !isfinite(e->y)) return false;
    if (!d->selection || !px_doc_selection_bounds(d, &s->bounds) || px_rect_is_empty(s->bounds)) {
        editor_status(ed, "Correção: selecione a área a corrigir e arraste a seleção até uma área boa.");
        return false;
    }
    if ((size_t)s->bounds.w * (size_t)s->bounds.h > PX_HEAL_MAX_PIXELS) {
        editor_status(ed, "Seleção grande demais para a correção; selecione uma área menor.");
        return false;
    }
    if (px_doc_selection_weight(d, (int)floorf(e->x), (int)floorf(e->y)) <= 0.0f) {
        editor_status(ed, "Correção: comece o arraste dentro da seleção.");
        return false;
    }
    if (!tool_pixels_only(ed)) return false;
    s->x0 = s->x1 = e->x;
    s->y0 = s->y1 = e->y;
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    (void)ed;
    PatchState *s = state;
    if (!isfinite(e->x) || !isfinite(e->y)) return;
    s->x1 = e->x;
    s->y1 = e->y;
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    PatchState *s = state;
    drag(ed, s, e);
    Session *ses = editor_session(ed);
    const int dx = (int)lroundf(s->x1 - s->x0), dy = (int)lroundf(s->y1 - s->y0);
    if (dx == 0 && dy == 0) return;
    PxRect changed;
    if (px_patch_selection(ses->doc, dx, dy, &changed)) session_commit_area(ses, "Correção", changed);
    else editor_status(ed, "A correção não mudou nada: a amostra ficou fora da camada ou igual à área.");
}

static void cancel(Editor *ed, void *state) {
    (void)ed;
    (void)state;
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    const PatchState *s = state;
    if (!dragging || ed->drag_tool != TOOL_PATCH) return;
    float dx = roundf(s->x1 - s->x0), dy = roundf(s->y1 - s->y0);
    float x0 = (float)s->bounds.x + dx, y0 = (float)s->bounds.y + dy;
    overlay_push(out, (Overlay){OVERLAY_RECT, x0, y0, x0 + (float)s->bounds.w, y0 + (float)s->bounds.h, NULL, 0});
    overlay_push(out, (Overlay){OVERLAY_LINE, s->x0, s->y0, s->x1, s->y1, NULL, 0});
}

const ToolOps tool_patch_ops = {sizeof(PatchState), press, drag, release, cancel, overlay, NULL, NULL, NULL, NULL};
