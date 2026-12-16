/*
 * tool_red_eye.c — Olhos vermelhos (especificacao/19): clique no olho ou arraste
 * um retângulo em volta dele; a mancha vermelha mais forte perto do centro vira
 * uma pupila escura (core/px_redeye.h).
 */
#include "core/px_redeye.h"
#include "editor/tools/tool_internal.h"

#include <math.h>

typedef struct RedEyeState {
    float x0, y0, x1, y1;
    float sx0, sy0; /* posição na tela, para distinguir clique de arraste */
    bool moved;
} RedEyeState;

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    RedEyeState *s = state;
    if (!isfinite(e->x) || !isfinite(e->y) || !tool_pixels_only(ed)) return false;
    s->x0 = s->x1 = e->x;
    s->y0 = s->y1 = e->y;
    s->sx0 = e->sx;
    s->sy0 = e->sy;
    s->moved = false;
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    (void)ed;
    RedEyeState *s = state;
    s->x1 = e->x;
    s->y1 = e->y;
    if (tool_moved(s->sx0, s->sy0, e)) s->moved = true;
}

/* Área de busca de um clique: um quadrado de 1/12 do menor lado da tela, com no mínimo 16 px. */
static PxRect click_area(const PxDocument *d, float x, float y) {
    float half = px_maxf(8.0f, (float)px_mini(d->width, d->height) / 24.0f);
    return tool_rect(x - half, y - half, x + half, y + half);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    RedEyeState *s = state;
    drag(ed, s, e);
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    PxRect area = s->moved ? tool_rect(s->x0, s->y0, s->x1, s->y1) : click_area(d, s->x0, s->y0);
    PxLayer *l = px_doc_active_layer(d);
    /* se nada mudar, a camada volta como era (a preparação pode ter aumentado os limites) */
    PxRaster *pixels = px_raster_retain(l->pixels);
    PxMask *mask = px_mask_retain(l->mask);
    const int lx = l->x, ly = l->y;
    PxRect dirty;
    if (px_red_eye(d, area, ed->ts.red_eye_pupil, ed->ts.red_eye_darken, &dirty)) {
        px_raster_release(pixels);
        px_mask_release(mask);
        session_commit_area(ses, "Olhos vermelhos", dirty);
    } else {
        px_layer_set_content(px_doc_active_layer(d), pixels, mask, lx, ly);
        session_invalidate_all(ses);
        editor_status(ed, "Olhos vermelhos: nenhum vermelho encontrado nessa área.");
    }
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)ed;
    const RedEyeState *s = state;
    if (dragging && s->moved) overlay_push(out, (Overlay){OVERLAY_RECT, s->x0, s->y0, s->x1, s->y1, NULL, 0});
}

const ToolOps tool_red_eye_ops = {
    .state_size = sizeof(RedEyeState),
    .press = press,
    .drag = drag,
    .release = release,
    .overlay = overlay,
};
