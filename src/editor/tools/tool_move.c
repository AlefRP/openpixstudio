/* tool_move.c — Mover: arrasta a camada ativa, as escolhidas e as vinculadas (especificacao/21). */
#include "editor/tools/tool_internal.h"
#include "editor/edit_multi.h"

#include <math.h>

#define MOVE_MAX (SESSION_PICK_MAX + 1)

typedef struct MoveState {
    int layer_x0, layer_y0; /* posição da camada ativa no início do gesto */
    float x0, y0;           /* ponto da imagem onde o gesto começou */
    int count;              /* camadas que andam junto (a ativa é a primeira) */
    uint32_t ids[MOVE_MAX];
    int start_x[MOVE_MAX], start_y[MOVE_MAX];
    bool has_content;       /* bordas dos pixels (alfa > 0) para o encaixe */
    PxRect content;         /* em coordenadas da camada */
} MoveState;

/* Desloca `position` (canto da camada) para que a borda esquerda/direita (ou superior/inferior) do conteúdo encaixe. */
static int snap_offset(const Editor *ed, const MoveState *s, bool horizontal, int position) {
    if (!s->has_content) return position;
    float start = (float)position + (float)(horizontal ? s->content.x : s->content.y);
    float end = start + (float)(horizontal ? s->content.w : s->content.h);
    float d0, d1;
    bool a = tool_snap_delta(ed, horizontal, start, &d0), b = tool_snap_delta(ed, horizontal, end, &d1);
    if (a && (!b || fabsf(d0) <= fabsf(d1))) return position + (int)lroundf(d0);
    if (b) return position + (int)lroundf(d1);
    return position;
}

/* Camada de forma também anda: o caminho segue o raster (especificacao/26). */
static bool movable(Editor *ed) {
    Session *s = editor_session(ed);
    const PxLayer *l = s ? px_doc_active_layer(s->doc) : NULL;
    if (l && l->kind == PX_LAYER_FILL && l->path && !px_doc_layer_locked(s->doc, s->doc->active)) return true;
    return editor_require_movable(ed);
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    if (!movable(ed)) return false;
    MoveState *s = state;
    const PxLayer *l = px_doc_active_layer(editor_session(ed)->doc);
    s->layer_x0 = l->x;
    s->layer_y0 = l->y;
    s->x0 = e->x;
    s->y0 = e->y;
    s->has_content = px_raster_content_bounds(l->pixels, &s->content);
    const PxDocument *d = editor_session(ed)->doc;
    int set[MOVE_MAX];
    s->count = edit_move_set(editor_session(ed), set, MOVE_MAX);
    for (int i = 0; i < s->count; ++i) {
        s->ids[i] = d->layers[set[i]].id;
        s->start_x[i] = d->layers[set[i]].x;
        s->start_y[i] = d->layers[set[i]].y;
    }
    return true;
}

/* As outras camadas do conjunto seguem o deslocamento final da ativa (já com encaixe). */
static void move_followers(PxDocument *d, const MoveState *s, int64_t dx, int64_t dy) {
    for (int i = 1; i < s->count; ++i) {
        int index = px_doc_find_layer(d, s->ids[i]);
        if (index < 0) continue;
        PxLayer *l = &d->layers[index];
        l->x = px_layer_offset_clamp(s->start_x[i] + dx, l->pixels->width);
        l->y = px_layer_offset_clamp(s->start_y[i] + dy, l->pixels->height);
    }
}

/* Deslocamento do gesto em pixels inteiros, limitado antes da conversão (com zoom mínimo o ponteiro vai longe). */
static int64_t drag_delta(float from, float to) {
    const float limit = 2.0f * (float)PX_LAYER_OFFSET_LIMIT;
    return (int64_t)lroundf(px_clampf(to - from, -limit, limit));
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    MoveState *s = state;
    Session *ses = editor_session(ed);
    PxLayer *l = px_doc_active_layer(ses->doc);
    int nx = px_layer_offset_clamp(s->layer_x0 + drag_delta(s->x0, e->x), l->pixels->width);
    int ny = px_layer_offset_clamp(s->layer_y0 + drag_delta(s->y0, e->y), l->pixels->height);
    nx = px_layer_offset_clamp(snap_offset(ed, s, true, nx), l->pixels->width);
    ny = px_layer_offset_clamp(snap_offset(ed, s, false, ny), l->pixels->height);
    if (nx != l->x || ny != l->y) {
        l->x = nx;
        l->y = ny;
        move_followers(ses->doc, s, (int64_t)nx - s->layer_x0, (int64_t)ny - s->layer_y0);
        session_invalidate_all(ses);
    }
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    MoveState *s = state;
    drag(ed, state, e);
    Session *ses = editor_session(ed);
    const PxLayer *l = px_doc_active_layer(ses->doc);
    if (l->x == s->layer_x0 && l->y == s->layer_y0) return;
    if (l->path) px_doc_refresh_fills(ses->doc); /* a forma pode ter entrado numa parte da tela sem pixels */
    session_commit(ses, "Mover");
}

static void cancel(Editor *ed, void *state) {
    MoveState *s = state;
    Session *ses = editor_session(ed);
    PxLayer *l = px_doc_active_layer(ses->doc);
    l->x = s->layer_x0;
    l->y = s->layer_y0;
    move_followers(ses->doc, s, 0, 0);
    session_invalidate_all(ses);
}

const ToolOps tool_move_ops = {sizeof(MoveState), press, drag, release, cancel, NULL, NULL, NULL, NULL, NULL};
