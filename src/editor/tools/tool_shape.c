/*
 * tool_shape.c — Formas: retângulo (com cantos arredondados), elipse, linha e
 * polígono/estrela, na cor da frente (a forma vem de ed->drag_tool).
 *
 * Arrastar define a caixa (ou os extremos da linha; no polígono, do centro para
 * fora). Shift mantém a proporção — quadrado, círculo, linha em múltiplos de 45°,
 * polígono em múltiplos de 15° — e Alt desenha a partir do centro.
 *
 * Modo Forma (padrão, especificacao/26): cada forma vira uma camada de forma acima
 * da ativa — preenchimento de cor sólida recortado pelo caminho, que continua
 * reeditável (cor, opacidade, estilo) e anda com a camada; a seleção não recorta.
 * Modo Pixels: com "Nova camada" a forma entra numa camada de pixels nova; sem ela,
 * pinta na camada ativa, como o degradê, recortada pela seleção. A camada bloqueada
 * recusa o gesto e um gesto confirmado é um único estado no histórico.
 */
#include "editor/tools/tool_internal.h"

#include <math.h>

#include "core/px_fill.h"
#include "core/px_path.h"

#define POLYGON_MAX_POINTS 200

typedef struct ShapeState {
    float x0, y0, x1, y1; /* imagem: ponto do clique e ponto atual */
    float sx0, sy0;       /* tela, para saber se houve arrasto */
    int mods;             /* modificadores do último evento (Shift/Alt mudam a forma ao vivo) */
    bool moved;
    float outline[(POLYGON_MAX_POINTS + 1) * 2]; /* contorno do polígono para a prévia */
    int outline_count;
} ShapeState;

/* Extremos efetivos da forma, já com Shift (proporção) e Alt (centro). */
static void shape_points(ToolId tool, const ShapeState *s, float *ax, float *ay, float *bx, float *by) {
    float dx = s->x1 - s->x0, dy = s->y1 - s->y0;
    const bool line = tool == TOOL_SHAPE_LINE;
    if (s->mods & ED_MOD_SHIFT) {
        if (line) {
            const float step = 3.14159265f / 4.0f;
            float length = hypotf(dx, dy), angle = roundf(atan2f(dy, dx) / step) * step;
            dx = cosf(angle) * length;
            dy = sinf(angle) * length;
        } else {
            float side = fmaxf(fabsf(dx), fabsf(dy));
            dx = copysignf(side, dx);
            dy = copysignf(side, dy);
        }
    }
    const bool centered = !line && (s->mods & ED_MOD_ALT);
    *ax = centered ? s->x0 - dx : s->x0;
    *ay = centered ? s->y0 - dy : s->y0;
    *bx = s->x0 + dx;
    *by = s->y0 + dy;
}

/* Raio e ângulo (graus, 0 = ponta para cima) do polígono; Shift arredonda a 15°. */
static void polygon_geometry(const ShapeState *s, float *radius, float *angle) {
    const float dx = s->x1 - s->x0, dy = s->y1 - s->y0;
    *radius = hypotf(dx, dy);
    float degrees = atan2f(dy, dx) * 180.0f / 3.14159265f + 90.0f;
    if (s->mods & ED_MOD_SHIFT) degrees = roundf(degrees / 15.0f) * 15.0f;
    *angle = degrees;
}

/* Caminho da forma em coordenadas do documento; NULL se não tiver área. */
static PxPath *shape_path(const Editor *ed, ToolId tool, const ShapeState *s) {
    if (tool == TOOL_SHAPE_POLYGON) {
        float radius, angle;
        polygon_geometry(s, &radius, &angle);
        return px_path_polygon(s->x0, s->y0, radius, ed->ts.polygon_sides, ed->ts.polygon_star, angle);
    }
    float ax, ay, bx, by;
    shape_points(tool, s, &ax, &ay, &bx, &by);
    if (tool == TOOL_SHAPE_LINE) return px_path_line(ax, ay, bx, by, ed->ts.line_width);
    PxRect r = tool_rect(ax, ay, bx, by);
    if (r.w <= 0 || r.h <= 0) return NULL;
    if (tool == TOOL_SHAPE_ELLIPSE) return px_path_ellipse((float)r.x, (float)r.y, (float)r.w, (float)r.h);
    return px_path_rect((float)r.x, (float)r.y, (float)r.w, (float)r.h, ed->ts.corner_radius);
}

/* Contorno da linha com a largura escolhida: um quadrilátero em volta do segmento. */
static bool line_quad(float ax, float ay, float bx, float by, float width, float out[8]) {
    float dx = bx - ax, dy = by - ay, length = hypotf(dx, dy);
    if (!(length > 0.0f) || !isfinite(length)) return false;
    float nx = -dy / length * width * 0.5f, ny = dx / length * width * 0.5f;
    const float quad[8] = {ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny};
    for (int i = 0; i < 8; ++i) out[i] = quad[i];
    return true;
}

/* Cobertura da forma no tamanho do documento, para o modo Pixels; NULL se ela não tiver área. */
static PxMask *shape_mask(const Editor *ed, ToolId tool, const ShapeState *s, const PxDocument *d) {
    float ax, ay, bx, by;
    shape_points(tool, s, &ax, &ay, &bx, &by);
    PxMask *m = px_mask_new(d->width, d->height);
    const bool rounded = tool == TOOL_SHAPE_RECT && ed->ts.corner_radius > 0.0f;
    if (tool == TOOL_SHAPE_POLYGON || rounded) { /* só pelo caminho */
        PxPath *path = shape_path(ed, tool, s);
        if (path) px_path_fill_mask(path, m, 0.0f, 0.0f);
        px_path_release(path);
    } else if (tool == TOOL_SHAPE_LINE) {
        float quad[8];
        if (line_quad(ax, ay, bx, by, ed->ts.line_width, quad)) px_mask_fill_polygon(m, quad, 4);
    } else {
        PxRect r = tool_rect(ax, ay, bx, by);
        if (tool == TOOL_SHAPE_ELLIPSE) px_mask_fill_ellipse(m, r);
        else px_mask_fill_rect(m, r);
    }
    PxRect bounds;
    if (!px_mask_bounds(m, &bounds)) {
        px_mask_release(m);
        return NULL;
    }
    return m;
}

/* A forma toca a área que pode receber pixels (a seleção, se houver)? */
static bool reaches_work_area(const PxDocument *d, const PxMask *m) {
    PxRect area, bounds;
    if (!px_mask_bounds(m, &bounds)) return false;
    area = px_rect_intersect(px_doc_rect(d), bounds);
    if (d->selection) {
        PxRect selected;
        if (!px_mask_bounds(d->selection, &selected)) return false;
        area = px_rect_intersect(area, selected);
    }
    return !px_rect_is_empty(area);
}

/* Contorno do polígono atual para a prévia (achatado, fechado). */
static void update_outline(const Editor *ed, ShapeState *s) {
    s->outline_count = 0;
    if (ed->drag_tool != TOOL_SHAPE_POLYGON) return;
    PxPath *path = shape_path(ed, TOOL_SHAPE_POLYGON, s);
    if (!path) return;
    const int n = px_mini(path->count, POLYGON_MAX_POINTS);
    for (int i = 0; i <= n; ++i) {
        const PxPathPoint *q = &path->points[i % n];
        s->outline[i * 2] = q->x;
        s->outline[i * 2 + 1] = q->y;
    }
    s->outline_count = n + 1;
    px_path_release(path);
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    /* Na camada ativa a recusa (bloqueada, texto, grupo) aparece já no clique. */
    if (!ed->ts.shape_vector && !ed->ts.shape_new_layer && !editor_require_unlocked(ed)) return false;
    ShapeState *s = state;
    s->x0 = s->x1 = e->x;
    s->y0 = s->y1 = e->y;
    tool_snap_point(ed, &s->x0, &s->y0);
    s->sx0 = e->sx;
    s->sy0 = e->sy;
    s->mods = e->mods;
    s->moved = false;
    s->outline_count = 0;
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    ShapeState *s = state;
    s->x1 = e->x;
    s->y1 = e->y;
    tool_snap_point(ed, &s->x1, &s->y1);
    s->mods = e->mods;
    s->moved = s->moved || tool_moved(s->sx0, s->sy0, e);
    update_outline(ed, s);
}

/* Modo Forma: uma camada de forma acima da ativa, um estado no histórico. */
static void release_vector(Editor *ed, ToolId tool, const ShapeState *s, const char *name) {
    PxPath *path = shape_path(ed, tool, s);
    if (!path) return;
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_SOLID, ed->ts.fg, ed->ts.bg);
    editor_flush_pending(ed); /* alteração contínua anterior é outro estado do histórico */
    const int index = px_doc_add_shape_layer(d, &spec, path, name);
    px_fill_spec_clear(&spec);
    px_path_release(path);
    if (index < 0) return;
    if (px_doc_layer_locked(d, index)) { /* dentro de um grupo bloqueado: o gesto não muda nada */
        editor_status(ed, "O grupo está bloqueado.");
        px_doc_delete_layer(d, index);
        return;
    }
    d->layers[index].opacity = ed->ts.shape_opacity;
    session_commit(ses, name);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    ShapeState *s = state;
    drag(ed, state, e);
    s->outline_count = 0;
    if (!s->moved) return;
    const ToolId tool = ed->drag_tool;
    const char *name = tool_info(tool)->name;
    if (ed->ts.shape_vector) {
        release_vector(ed, tool, s, name);
        return;
    }
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    PxMask *m = shape_mask(ed, tool, s, d);
    if (!m) return;
    if (!reaches_work_area(d, m)) {
        px_mask_release(m);
        editor_status(ed, "A forma ficou fora da seleção.");
        return;
    }
    editor_flush_pending(ed); /* alteração contínua anterior é outro estado do histórico */
    const bool new_layer = ed->ts.shape_new_layer;
    if (new_layer) px_doc_add_layer(d, name);
    /* A camada nova herda o bloqueio de um grupo bloqueado: aí o gesto não muda nada. */
    if (new_layer && !editor_require_unlocked(ed)) {
        px_doc_delete_layer(d, d->active);
        px_mask_release(m);
        return;
    }
    PxRect dirty;
    bool ok = px_fill_mask(d, m, ed->ts.fg, ed->ts.shape_opacity, &dirty);
    px_mask_release(m);
    if (!ok) {
        if (new_layer) px_doc_delete_layer(d, d->active);
        return;
    }
    if (new_layer) session_commit(ses, name);
    else session_commit_area(ses, name, dirty);
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    const ShapeState *s = state;
    if (!dragging) return;
    if (ed->drag_tool == TOOL_SHAPE_POLYGON) {
        if (s->outline_count > 1) overlay_push(out, (Overlay){OVERLAY_PATH, 0, 0, 0, 0, s->outline, s->outline_count});
        return;
    }
    float ax, ay, bx, by;
    shape_points(ed->drag_tool, s, &ax, &ay, &bx, &by);
    if (ed->drag_tool == TOOL_SHAPE_LINE) {
        overlay_push(out, (Overlay){OVERLAY_LINE, ax, ay, bx, by, NULL, 0});
        return;
    }
    PxRect r = tool_rect(ax, ay, bx, by);
    OverlayKind kind = ed->drag_tool == TOOL_SHAPE_ELLIPSE ? OVERLAY_ELLIPSE : OVERLAY_RECT;
    overlay_push(out, (Overlay){kind, (float)r.x, (float)r.y, (float)(r.x + r.w), (float)(r.y + r.h), NULL, 0});
}

const ToolOps tool_shape_ops = {sizeof(ShapeState), press, drag, release, NULL, overlay, NULL, NULL, NULL, NULL};
