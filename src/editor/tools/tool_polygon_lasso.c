/*
 * tool_polygon_lasso.c — Laço poligonal: cada clique acrescenta um vértice.
 *
 * Diferente das outras ferramentas, o gesto não termina ao soltar o botão: o
 * polígono fica "em construção" entre os cliques. Fecha com Enter, com um
 * clique sobre o primeiro vértice ou com um segundo clique no mesmo ponto
 * (o clique duplo chega ao editor como dois cliques); Esc abandona e
 * Backspace/Delete tiram o último vértice. Trocar de ferramenta ou de
 * documento abandona o polígono (ToolOps.deactivate).
 */
#include "editor/tools/tool_internal.h"

#include <math.h>
#include <stdlib.h>

/* Distância, em pixels de tela, que conta como "o mesmo ponto". */
#define CLOSE_DISTANCE 4.0f

typedef struct PolygonState {
    PxSelOp op;    /* decidido no primeiro clique (Shift/Alt) */
    float *points; /* x0, y0, x1, y1, ... em coordenadas da imagem */
    int count, cap;
} PolygonState;

static void add_point(PolygonState *s, float x, float y) {
    if (s->count == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 32;
        s->points = px_realloc(s->points, (size_t)s->cap * 2u * sizeof(float));
    }
    s->points[s->count * 2] = x;
    s->points[s->count * 2 + 1] = y;
    s->count++;
}

/* O evento caiu sobre o vértice `index`? A folga é em pixels de tela, qualquer que seja o zoom. */
static bool near_vertex(const Editor *ed, const PolygonState *s, int index, const PointerEvent *e) {
    float zoom = editor_session(ed)->view.zoom;
    return fabsf(e->x - s->points[index * 2]) * zoom <= CLOSE_DISTANCE &&
           fabsf(e->y - s->points[index * 2 + 1]) * zoom <= CLOSE_DISTANCE;
}

/* Fecha o polígono: vira seleção (um estado no histórico) ou, com menos de três vértices, um clique simples. */
static void finish(Editor *ed, PolygonState *s) {
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    if (s->count >= 3) {
        PxMask *m = px_mask_new(d->width, d->height);
        px_mask_fill_polygon(m, s->points, s->count);
        editor_flush_pending(ed);
        px_doc_apply_selection(d, m, s->op);
        session_commit(ses, "Laço poligonal");
    } else if (s->op == PX_SEL_REPLACE && d->selection) {
        editor_flush_pending(ed);
        px_doc_deselect(d);
        session_commit(ses, "Desmarcar");
    }
    s->count = 0;
}

/* Vértice no ponto do clique, encaixado em guias, grade e bordas. */
static void add_snapped(const Editor *ed, PolygonState *s, const PointerEvent *e) {
    float x = e->x, y = e->y;
    tool_snap_point(ed, &x, &y);
    add_point(s, x, y);
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    PolygonState *s = state;
    if (s->count == 0) {
        s->op = tool_selection_op(ed, e->mods);
        add_snapped(ed, s, e);
    } else if (near_vertex(ed, s, s->count - 1, e) || (s->count >= 3 && near_vertex(ed, s, 0, e))) {
        finish(ed, s);
    } else {
        add_snapped(ed, s, e);
    }
    return false; /* cada clique é um gesto completo; o polígono continua no estado */
}

static bool key(Editor *ed, void *state, int key_code, int mods) {
    PolygonState *s = state;
    if (s->count == 0 || (mods & (ED_MOD_CTRL | ED_MOD_ALT))) return false;
    switch (key_code) {
    case ED_KEY_ENTER:
    case ED_KEY_KP_ENTER:
        finish(ed, s);
        return true;
    case ED_KEY_ESCAPE:
        s->count = 0;
        return true;
    case ED_KEY_BACKSPACE:
    case ED_KEY_DELETE:
        s->count--;
        return true;
    default:
        return false;
    }
}

static void deactivate(Editor *ed, void *state) {
    (void)ed;
    ((PolygonState *)state)->count = 0;
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)dragging;
    const PolygonState *s = state;
    if (s->count == 0) return;
    if (s->count > 1) overlay_push(out, (Overlay){OVERLAY_PATH, 0, 0, 0, 0, s->points, s->count});
    if (ed->hovering) { /* elástico do último vértice até o ponteiro */
        const float *last = &s->points[(s->count - 1) * 2];
        overlay_push(out, (Overlay){OVERLAY_LINE, last[0], last[1], ed->hover_x, ed->hover_y, NULL, 0});
    }
}

static void destroy(void *state) { free(((PolygonState *)state)->points); }

const ToolOps tool_polygon_lasso_ops = {
    .state_size = sizeof(PolygonState),
    .press = press,
    .overlay = overlay,
    .destroy = destroy,
    .key = key,
    .deactivate = deactivate,
};
