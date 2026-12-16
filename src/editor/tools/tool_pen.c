/*
 * tool_pen.c — Caneta: caminho de curvas de Bézier que vira seleção ou, no modo
 * Forma (especificacao/26), uma camada de forma com a cor da frente.
 *
 * Clique cria um ponto de canto; clicar e arrastar cria um ponto suave, com a
 * alça de saída no ponteiro e a de entrada espelhada. Como no laço poligonal,
 * o caminho fica "em construção" entre os gestos: clicar no primeiro ponto,
 * clicar de novo no último ou Enter fecha o caminho e o transforma em seleção
 * (Shift/Alt no primeiro clique: adicionar, subtrair ou intersectar); Esc
 * abandona e Backspace/Delete tiram o último ponto. Trocar de ferramenta ou de
 * documento abandona o caminho. Preencher e contornar a seleção depois usam os
 * comandos de Editar, que já respeitam bloqueio e histórico.
 */
#include "editor/edit_shape.h"
#include "editor/tools/tool_internal.h"

#include <math.h>
#include <stdlib.h>

#define CLOSE_DISTANCE 5.0f /* px de tela que contam como "o mesmo ponto" */
#define CURVE_STEPS 24      /* segmentos retos por trecho curvo */
#define MARKER 3.0f         /* meio lado, em px de tela, do quadrado que marca um ponto */

typedef struct PenAnchor {
    float x, y;   /* ponto, em coordenadas da imagem */
    float hx, hy; /* alça de saída; a de entrada é o espelho em relação ao ponto */
} PenAnchor;

typedef struct PenState {
    PxSelOp op; /* decidido no primeiro clique */
    PenAnchor *anchors;
    int count, cap;
    float *flat; /* caminho achatado (x0, y0, x1, y1, ...) para a prévia e a seleção */
    int flat_count, flat_cap;
    float sx0, sy0; /* tela, no clique: arrasto curto não cria alça */
} PenState;

static void push_flat(PenState *s, float x, float y) {
    if (s->flat_count == s->flat_cap) {
        s->flat_cap = s->flat_cap ? s->flat_cap * 2 : 64;
        s->flat = px_realloc(s->flat, (size_t)s->flat_cap * 2u * sizeof(float));
    }
    s->flat[s->flat_count * 2] = x;
    s->flat[s->flat_count * 2 + 1] = y;
    s->flat_count++;
}

static bool is_corner(const PenAnchor *a) { return a->hx == a->x && a->hy == a->y; }

/* Trecho a→b: reta entre pontos de canto, cúbica quando houver alça. */
static void flatten_segment(PenState *s, const PenAnchor *a, const PenAnchor *b) {
    if (is_corner(a) && is_corner(b)) {
        push_flat(s, b->x, b->y);
        return;
    }
    const float x1 = a->hx, y1 = a->hy;                     /* saída de a */
    const float x2 = 2.0f * b->x - b->hx, y2 = 2.0f * b->y - b->hy; /* entrada de b */
    for (int k = 1; k <= CURVE_STEPS; ++k) {
        float t = (float)k / CURVE_STEPS, u = 1.0f - t;
        float w0 = u * u * u, w1 = 3.0f * u * u * t, w2 = 3.0f * u * t * t, w3 = t * t * t;
        push_flat(s, w0 * a->x + w1 * x1 + w2 * x2 + w3 * b->x, w0 * a->y + w1 * y1 + w2 * y2 + w3 * b->y);
    }
}

/* Recalcula o caminho achatado; `closed` inclui o trecho do último ponto ao primeiro. */
static void flatten(PenState *s, bool closed) {
    s->flat_count = 0;
    if (s->count == 0) return;
    push_flat(s, s->anchors[0].x, s->anchors[0].y);
    for (int i = 0; i + 1 < s->count; ++i) flatten_segment(s, &s->anchors[i], &s->anchors[i + 1]);
    if (closed && s->count > 1) {
        flatten_segment(s, &s->anchors[s->count - 1], &s->anchors[0]);
        s->flat_count--; /* o fim repete o começo; o polígono já se fecha sozinho */
    }
}

static void add_anchor(PenState *s, float x, float y) {
    if (s->count == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 16;
        s->anchors = px_realloc(s->anchors, (size_t)s->cap * sizeof(PenAnchor));
    }
    s->anchors[s->count++] = (PenAnchor){x, y, x, y};
    flatten(s, false);
}

static void clear(PenState *s) {
    s->count = 0;
    s->flat_count = 0;
}

static bool near_anchor(const Editor *ed, const PenState *s, int index, const PointerEvent *e) {
    float zoom = editor_session(ed)->view.zoom;
    return fabsf(e->x - s->anchors[index].x) * zoom <= CLOSE_DISTANCE &&
           fabsf(e->y - s->anchors[index].y) * zoom <= CLOSE_DISTANCE;
}

/* Caminho fechado com as âncoras e alças (entrada = espelho da saída), coordenadas da imagem. */
static PxPath *as_path(const PenState *s) {
    const size_t n = 4u + (size_t)s->count * PX_PATH_POINT_VALUES;
    float *v = px_malloc(n * sizeof *v);
    v[0] = (float)PX_PATH_NONZERO;
    v[1] = 1.0f; /* um subcaminho */
    v[2] = 1.0f; /* fechado */
    v[3] = (float)s->count;
    for (int i = 0; i < s->count; ++i) {
        const PenAnchor *a = &s->anchors[i];
        float *p = v + 4 + i * PX_PATH_POINT_VALUES;
        p[0] = a->x, p[1] = a->y;
        p[2] = 2.0f * a->x - a->hx, p[3] = 2.0f * a->y - a->hy;
        p[4] = a->hx, p[5] = a->hy;
    }
    PxPath *path = px_path_decode(v, n);
    free(v);
    return path;
}

/* O caminho cobre alguma área, dentro ou fora da tela? Mede numa cópia reduzida a 256 px. */
static bool has_area(const PxPath *path) {
    float b[4];
    if (!px_path_bounds(path, b) || b[2] <= b[0] || b[3] <= b[1]) return false;
    const double scale = 256.0 / px_maxf(px_maxf(b[2] - b[0], b[3] - b[1]), 1.0f);
    const double m[6] = {scale, 0, 0, scale, -b[0] * scale, -b[1] * scale};
    PxPath *small = px_path_transformed(path, m);
    const bool area = small && px_path_area_in(small, 258, 258) > 0.0;
    px_path_release(small);
    return area;
}

/* Modo Forma: o caminho com área vira camada de forma (um estado). */
static void finish_shape(Editor *ed, PenState *s) {
    PxPath *path = s->count >= 2 ? as_path(s) : NULL;
    if (path && !has_area(path)) {
        px_path_release(path);
        path = NULL;
    }
    if (path) edit_shape_add_from_tool(ed, path, NULL, "Forma");
    else editor_status(ed, "O caminho não fecha uma área.");
    px_path_release(path);
    clear(s);
}

/* Fecha o caminho: vira seleção (um estado no histórico) ou, sem área, um clique simples. */
static void finish(Editor *ed, PenState *s) {
    if (ed->ts.pen_shape) {
        finish_shape(ed, s);
        return;
    }
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    flatten(s, true);
    PxMask *m = NULL;
    PxRect bounds;
    if (s->flat_count >= 3) {
        m = px_mask_new(d->width, d->height);
        px_mask_fill_polygon(m, s->flat, s->flat_count);
        if (!px_mask_bounds(m, &bounds)) { /* caminho sem área: vale como clique simples */
            px_mask_release(m);
            m = NULL;
        }
    }
    if (m) {
        editor_flush_pending(ed);
        px_doc_apply_selection(d, m, s->op);
        session_commit(ses, "Caneta");
    } else if (s->op == PX_SEL_REPLACE && d->selection) {
        editor_flush_pending(ed);
        px_doc_deselect(d);
        session_commit(ses, "Desmarcar");
    }
    clear(s);
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    PenState *s = state;
    if (s->count > 0 && (near_anchor(ed, s, s->count - 1, e) || (s->count >= 2 && near_anchor(ed, s, 0, e)))) {
        finish(ed, s);
        return false;
    }
    if (s->count == 0) s->op = tool_selection_op(ed, e->mods);
    float x = e->x, y = e->y;
    tool_snap_point(ed, &x, &y);
    add_anchor(s, x, y);
    s->sx0 = e->sx;
    s->sy0 = e->sy;
    return true; /* arrastar puxa a alça do ponto novo */
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    (void)ed;
    PenState *s = state;
    if (s->count == 0) return;
    PenAnchor *a = &s->anchors[s->count - 1];
    if (tool_moved(s->sx0, s->sy0, e)) {
        a->hx = e->x;
        a->hy = e->y;
    } else {
        a->hx = a->x;
        a->hy = a->y;
    }
    flatten(s, false);
}

static void release(Editor *ed, void *state, const PointerEvent *e) { drag(ed, state, e); }

static bool key(Editor *ed, void *state, int key_code, int mods) {
    PenState *s = state;
    if (s->count == 0 || (mods & (ED_MOD_CTRL | ED_MOD_ALT))) return false;
    switch (key_code) {
    case ED_KEY_ENTER:
    case ED_KEY_KP_ENTER:
        finish(ed, s);
        return true;
    case ED_KEY_ESCAPE:
        clear(s);
        return true;
    case ED_KEY_BACKSPACE:
    case ED_KEY_DELETE:
        s->count--;
        flatten(s, false);
        return true;
    default:
        return false;
    }
}

static void deactivate(Editor *ed, void *state) {
    (void)ed;
    clear(state);
}

static void marker(OverlayList *out, const PenAnchor *a, float zoom) {
    float half = MARKER / px_maxf(zoom, 0.01f);
    overlay_push(out, (Overlay){OVERLAY_RECT, a->x - half, a->y - half, a->x + half, a->y + half, NULL, 0});
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    const PenState *s = state;
    if (s->count == 0) return;
    const float zoom = editor_session(ed)->view.zoom;
    if (s->flat_count > 1) overlay_push(out, (Overlay){OVERLAY_PATH, 0, 0, 0, 0, s->flat, s->flat_count});
    const PenAnchor *last = &s->anchors[s->count - 1];
    if (!is_corner(last)) /* alças do ponto atual: entrada espelhada e saída */
        overlay_push(out, (Overlay){OVERLAY_LINE, 2.0f * last->x - last->hx, 2.0f * last->y - last->hy, last->hx,
                                    last->hy, NULL, 0});
    if (!dragging && ed->hovering) /* elástico do último ponto até o ponteiro */
        overlay_push(out, (Overlay){OVERLAY_LINE, last->x, last->y, ed->hover_x, ed->hover_y, NULL, 0});
    marker(out, &s->anchors[0], zoom);
    if (s->count > 1) marker(out, last, zoom);
}

static void destroy(void *state) {
    PenState *s = state;
    free(s->anchors);
    free(s->flat);
}

const ToolOps tool_pen_ops = {
    .state_size = sizeof(PenState),
    .press = press,
    .drag = drag,
    .release = release,
    .overlay = overlay,
    .destroy = destroy,
    .key = key,
    .deactivate = deactivate,
};
