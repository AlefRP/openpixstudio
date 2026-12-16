/*
 * tool_direct.c — Seleção direta (A): edita os pontos da camada de forma
 * (especificacao/26).
 *
 * Clicar num ponto o escolhe; arrastar move a âncora com as duas alças (Shift
 * prende na horizontal ou vertical). As alças do ponto escolhido aparecem e podem
 * ser puxadas: num ponto suave a alça oposta acompanha a direção, mantendo o
 * próprio comprimento; com Alt cada alça anda sozinha. Alt+arrastar uma âncora
 * puxa alças novas e simétricas; Alt+clique a transforma em canto. Arrastar
 * dentro da forma move o caminho inteiro; clicar numa forma de outra camada a
 * torna ativa. Delete apaga o ponto escolhido, as setas o movem 1 px (Shift:
 * 10 px) e Esc solta a escolha. Cada gesto é um estado no histórico.
 */
#include "editor/edit_multi.h"
#include "editor/edit_shape.h"
#include "editor/tools/tool_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HIT 6.0f             /* px de tela que contam como "em cima do ponto" */
#define OVERLAY_ANCHORS 8192 /* acima disso, só o contorno aparece */

typedef enum Grab { GRAB_NONE, GRAB_ANCHOR, GRAB_IN, GRAB_OUT, GRAB_PULL, GRAB_PATH } Grab;

typedef struct DirectState {
    uint32_t layer_id; /* camada do ponto escolhido */
    int anchor;        /* ponto escolhido (índice global no caminho) ou −1 */
    Grab grab;
    int index;         /* camada em edição durante o gesto */
    PxPath *work;      /* cópia só desta ferramenta, alterada durante o gesto */
    PxPathPoint *base; /* pontos no clique */
    float x0, y0, sx0, sy0;
    bool changed;
    /* desenho (refeito a cada pedido de sobreposição) */
    float *outline, *anchors, *handles, *handle_ends, chosen[2];
    int outline_cap, anchors_cap;
} DirectState;

/* Caminho da camada `index` (coordenadas do documento) se for uma forma; NULL senão. */
static PxPath *shape_of(const PxDocument *d, int index) {
    return index >= 0 && index < d->layer_count && d->layers[index].path ? px_doc_shape_path(d, index) : NULL;
}

static bool near(const Editor *ed, float ax, float ay, float bx, float by) {
    const float zoom = px_maxf(editor_session(ed)->view.zoom, 0.01f);
    return fabsf(ax - bx) * zoom <= HIT && fabsf(ay - by) * zoom <= HIT;
}

static bool is_corner_in(const PxPathPoint *p) { return p->in_x == p->x && p->in_y == p->y; }
static bool is_corner_out(const PxPathPoint *p) { return p->out_x == p->x && p->out_y == p->y; }

/* Âncora mais próxima do ponteiro, dentro da tolerância; −1 se nenhuma. */
static int hit_anchor(const Editor *ed, const PxPath *p, float x, float y) {
    int best = -1;
    float best_d = INFINITY;
    for (int i = 0; i < p->count; ++i) {
        const PxPathPoint *q = &p->points[i];
        if (!near(ed, q->x, q->y, x, y)) continue;
        const float d = hypotf(q->x - x, q->y - y);
        if (d < best_d) best = i, best_d = d;
    }
    return best;
}

static void drop_work(DirectState *s) {
    px_path_release(s->work);
    s->work = NULL;
    free(s->base);
    s->base = NULL;
    s->grab = GRAB_NONE;
}

/* Começa o gesto na camada `index`: cópia de trabalho e pontos de partida. */
static bool take(DirectState *s, PxPath *path, int index, Grab grab, const PointerEvent *e) {
    s->work = path; /* nova referência só nossa: pode ser alterada */
    s->base = px_malloc((size_t)path->count * sizeof *s->base);
    memcpy(s->base, path->points, (size_t)path->count * sizeof *s->base);
    s->index = index;
    s->grab = grab;
    s->x0 = e->x, s->y0 = e->y, s->sx0 = e->sx, s->sy0 = e->sy;
    s->changed = false;
    return true;
}

/* Põe a cópia de trabalho no documento (prévia ao vivo; o estado só no fim do gesto). */
static void apply(Editor *ed, DirectState *s) {
    Session *ses = editor_session(ed);
    const size_t n = px_path_encoded_size(s->work);
    float *v = px_malloc(n * sizeof *v);
    px_path_encode(s->work, v);
    PxPath *checked = px_path_decode(v, n); /* a mesma validação da ABI */
    free(v);
    if (checked && px_doc_set_shape_path(ses->doc, s->index, checked)) {
        s->changed = true;
        session_invalidate_all(ses);
    }
    px_path_release(checked);
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    DirectState *s = state;
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    drop_work(s);
    const bool alt = (e->mods & ED_MOD_ALT) != 0;
    int index = d->active;
    PxPath *path = shape_of(d, index);
    if (path && s->layer_id == d->layers[index].id && s->anchor >= 0 && s->anchor < path->count) {
        const PxPathPoint *q = &path->points[s->anchor]; /* alças do ponto escolhido primeiro */
        Grab grab = !is_corner_out(q) && near(ed, q->out_x, q->out_y, e->x, e->y) ? GRAB_OUT
                    : !is_corner_in(q) && near(ed, q->in_x, q->in_y, e->x, e->y) ? GRAB_IN
                                                                                    : GRAB_NONE;
        if (grab != GRAB_NONE) {
            if (px_doc_layer_locked(d, index)) goto locked;
            editor_flush_pending(ed);
            return take(s, path, index, grab, e);
        }
    }
    int anchor = path ? hit_anchor(ed, path, e->x, e->y) : -1;
    Grab grab = anchor >= 0 ? (alt ? GRAB_PULL : GRAB_ANCHOR) : GRAB_NONE;
    if (grab == GRAB_NONE && path && px_path_contains(path, e->x, e->y)) grab = GRAB_PATH;
    if (grab == GRAB_NONE) { /* outra forma visível debaixo do ponteiro vira a ativa */
        px_path_release(path);
        path = NULL;
        for (int i = d->layer_count - 1; i >= 0 && !path; --i) {
            if (!d->layers[i].visible || !d->layers[i].path) continue;
            PxPath *other = shape_of(d, i);
            if (px_path_contains(other, e->x, e->y)) {
                path = other;
                index = i;
            } else {
                px_path_release(other);
            }
        }
        if (!path) {
            s->anchor = -1; /* clique no vazio solta o ponto */
            return false;
        }
        edit_layer_pick(ed, index, ED_PICK_ONLY);
        grab = GRAB_PATH;
    }
    s->layer_id = d->layers[index].id;
    if (grab != GRAB_PATH) s->anchor = anchor;
    else if (anchor < 0) s->anchor = -1;
    if (px_doc_layer_locked(d, index)) goto locked;
    editor_flush_pending(ed);
    return take(s, path, index, grab, e);
locked:
    px_path_release(path);
    editor_status(ed, "A camada \"%s\" está bloqueada.", d->layers[index].name);
    return false;
}

/* Num ponto suave as alças são opostas; a oposta segue a direção da puxada, com o próprio comprimento. */
static void mirror_direction(const PxPathPoint *b, float hx, float hy, float ox, float oy, float *rx, float *ry) {
    const float ax = hx - b->x, ay = hy - b->y, length = hypotf(ox - b->x, oy - b->y), pulled = hypotf(ax, ay);
    if (pulled <= 0.0f) {
        *rx = ox, *ry = oy;
        return;
    }
    *rx = b->x - ax / pulled * length;
    *ry = b->y - ay / pulled * length;
}

static bool smooth(const PxPathPoint *b) {
    if (is_corner_in(b) || is_corner_out(b)) return false;
    const float ix = b->in_x - b->x, iy = b->in_y - b->y, ox = b->out_x - b->x, oy = b->out_y - b->y;
    const float li = hypotf(ix, iy), lo = hypotf(ox, oy);
    return fabsf(ix * oy - iy * ox) <= 0.02f * li * lo && ix * ox + iy * oy < 0.0f; /* colineares e opostas */
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    (void)ed;
    DirectState *s = state;
    if (!s->work) return;
    PxPathPoint *pts = s->work->points;
    memcpy(pts, s->base, (size_t)s->work->count * sizeof *pts);
    if (tool_moved(s->sx0, s->sy0, e)) {
        float dx = e->x - s->x0, dy = e->y - s->y0;
        if ((e->mods & ED_MOD_SHIFT) && s->grab != GRAB_IN && s->grab != GRAB_OUT) {
            if (fabsf(dx) >= fabsf(dy)) dy = 0.0f;
            else dx = 0.0f;
        }
        const bool alt = (e->mods & ED_MOD_ALT) != 0;
        PxPathPoint *p = s->anchor >= 0 && s->anchor < s->work->count ? &pts[s->anchor] : NULL;
        const PxPathPoint *b = p ? &s->base[s->anchor] : NULL;
        switch (s->grab) {
        case GRAB_ANCHOR:
            if (!p) break;
            p->x += dx, p->y += dy, p->in_x += dx, p->in_y += dy, p->out_x += dx, p->out_y += dy;
            break;
        case GRAB_OUT:
        case GRAB_IN: {
            if (!p) break;
            const bool out = s->grab == GRAB_OUT;
            const float hx = (out ? b->out_x : b->in_x) + dx, hy = (out ? b->out_y : b->in_y) + dy;
            if (out) p->out_x = hx, p->out_y = hy;
            else p->in_x = hx, p->in_y = hy;
            if (!alt && smooth(b)) {
                if (out) mirror_direction(b, hx, hy, b->in_x, b->in_y, &p->in_x, &p->in_y);
                else mirror_direction(b, hx, hy, b->out_x, b->out_y, &p->out_x, &p->out_y);
            }
            break;
        }
        case GRAB_PULL: /* alças novas e simétricas a partir da âncora */
            if (!p) break;
            p->out_x = e->x, p->out_y = e->y;
            p->in_x = 2.0f * p->x - e->x, p->in_y = 2.0f * p->y - e->y;
            break;
        case GRAB_PATH:
            for (int i = 0; i < s->work->count; ++i) {
                PxPathPoint *q = &pts[i];
                q->x += dx, q->y += dy, q->in_x += dx, q->in_y += dy, q->out_x += dx, q->out_y += dy;
            }
            break;
        default:
            break;
        }
    } else if (s->grab == GRAB_PULL && s->anchor >= 0) { /* Alt+clique: vira canto */
        PxPathPoint *p = &pts[s->anchor];
        p->in_x = p->out_x = p->x;
        p->in_y = p->out_y = p->y;
    }
    apply(ed, s);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    DirectState *s = state;
    if (!s->work) return;
    drag(ed, state, e);
    Session *ses = editor_session(ed);
    /* clique sem arrastar devolve os mesmos pontos: não vira estado */
    const bool same = memcmp(s->work->points, s->base, (size_t)s->work->count * sizeof *s->base) == 0;
    if (s->changed && !same) session_commit(ses, s->grab == GRAB_PATH ? "Mover forma" : "Editar ponto");
    else if (s->changed) session_invalidate_all(ses);
    drop_work(s);
}

static void cancel(Editor *ed, void *state) {
    DirectState *s = state;
    if (!s->work) return;
    if (s->changed) { /* volta ao caminho do clique */
        memcpy(s->work->points, s->base, (size_t)s->work->count * sizeof *s->work->points);
        apply(ed, s);
    }
    drop_work(s);
}

/* Caminho sem o ponto `k`: o subcaminho com um ponto só some; sem nenhum, NULL. */
static PxPath *without_point(const PxPath *p, int k) {
    const size_t n = px_path_encoded_size(p);
    float *v = px_malloc(n * sizeof *v), *out = px_malloc(n * sizeof *out);
    px_path_encode(p, v);
    size_t at = 2, w = 2;
    int subs = 0, first = 0;
    out[0] = v[0];
    for (int sub = 0; sub < p->sub_count; ++sub) {
        const int count = (int)v[at + 1];
        const bool here = k >= first && k < first + count;
        if (here && count <= 2) { /* sobraria um ponto solto: o subcaminho sai */
        } else {
            out[w] = v[at];
            out[w + 1] = (float)(here ? count - 1 : count);
            size_t dst = w + 2;
            for (int i = 0; i < count; ++i) {
                if (here && first + i == k) continue;
                memcpy(out + dst, v + at + 2 + (size_t)i * PX_PATH_POINT_VALUES, PX_PATH_POINT_VALUES * sizeof *out);
                dst += PX_PATH_POINT_VALUES;
            }
            w = dst;
            ++subs;
        }
        at += 2 + (size_t)count * PX_PATH_POINT_VALUES;
        first += count;
    }
    out[1] = (float)subs;
    PxPath *result = subs ? px_path_decode(out, w) : NULL;
    free(v);
    free(out);
    return result;
}

static bool key(Editor *ed, void *state, int key_code, int mods) {
    DirectState *s = state;
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    if (s->anchor < 0 || (mods & (ED_MOD_CTRL | ED_MOD_ALT))) return false;
    PxPath *path = shape_of(d, d->active);
    if (!path || d->layers[d->active].id != s->layer_id || s->anchor >= path->count) {
        px_path_release(path);
        s->anchor = -1;
        return false;
    }
    bool handled = true;
    switch (key_code) {
    case ED_KEY_ESCAPE:
        s->anchor = -1;
        break;
    case ED_KEY_BACKSPACE:
    case ED_KEY_DELETE: {
        PxPath *shorter = without_point(path, s->anchor);
        if (!shorter) {
            editor_status(ed, "A forma precisa de pelo menos um trecho; para tirá-la, apague a camada.");
        } else if (edit_shape_set_path(ed, d->active, shorter)) {
            s->anchor = -1;
        }
        px_path_release(shorter);
        break;
    }
    case ED_KEY_LEFT:
    case ED_KEY_RIGHT:
    case ED_KEY_UP:
    case ED_KEY_DOWN: {
        const float step = (mods & ED_MOD_SHIFT) ? 10.0f : 1.0f;
        const float dx = key_code == ED_KEY_LEFT ? -step : key_code == ED_KEY_RIGHT ? step : 0.0f;
        const float dy = key_code == ED_KEY_UP ? -step : key_code == ED_KEY_DOWN ? step : 0.0f;
        PxPath *moved = px_path_translated(path, 0, 0); /* cópia só nossa */
        PxPathPoint *p = &moved->points[s->anchor];
        p->x += dx, p->y += dy, p->in_x += dx, p->in_y += dy, p->out_x += dx, p->out_y += dy;
        edit_shape_set_path(ed, d->active, moved);
        px_path_release(moved);
        break;
    }
    default:
        handled = false;
    }
    px_path_release(path);
    return handled;
}

static void deactivate(Editor *ed, void *state) {
    cancel(ed, state);
    ((DirectState *)state)->anchor = -1;
}

static void overlay(const Editor *ed, const void *cstate, bool dragging, OverlayList *out) {
    (void)dragging;
    DirectState *s = (DirectState *)cstate; /* só os buffers de desenho mudam: são da ferramenta */
    const PxDocument *d = editor_session(ed)->doc;
    PxPath *path = shape_of(d, d->active);
    if (!path) return;
    const int n = px_path_outline(path, &s->outline, &s->outline_cap);
    if (n > 0) overlay_push(out, (Overlay){OVERLAY_SEGMENTS, 0, 0, 0, 0, s->outline, n});
    if (path->count <= OVERLAY_ANCHORS) {
        if (path->count > s->anchors_cap) {
            s->anchors_cap = path->count;
            s->anchors = px_realloc(s->anchors, (size_t)s->anchors_cap * 2u * sizeof(float));
        }
        for (int i = 0; i < path->count; ++i) {
            s->anchors[i * 2] = path->points[i].x;
            s->anchors[i * 2 + 1] = path->points[i].y;
        }
        overlay_push(out, (Overlay){OVERLAY_POINTS, OVERLAY_MARK_SQUARE, 0, 0, 0, s->anchors, path->count});
    }
    if (d->layers[d->active].id == s->layer_id && s->anchor >= 0 && s->anchor < path->count) {
        const PxPathPoint *q = &path->points[s->anchor];
        if (!s->handles) s->handles = px_malloc(8 * sizeof(float));
        if (!s->handle_ends) s->handle_ends = px_malloc(4 * sizeof(float));
        int lines = 0, ends = 0;
        if (!is_corner_in(q)) {
            const float seg[4] = {q->x, q->y, q->in_x, q->in_y};
            memcpy(s->handles + lines * 2, seg, sizeof seg);
            lines += 2;
            s->handle_ends[ends * 2] = q->in_x, s->handle_ends[ends * 2 + 1] = q->in_y, ++ends;
        }
        if (!is_corner_out(q)) {
            const float seg[4] = {q->x, q->y, q->out_x, q->out_y};
            memcpy(s->handles + lines * 2, seg, sizeof seg);
            lines += 2;
            s->handle_ends[ends * 2] = q->out_x, s->handle_ends[ends * 2 + 1] = q->out_y, ++ends;
        }
        if (lines) overlay_push(out, (Overlay){OVERLAY_SEGMENTS, 0, 0, 0, 0, s->handles, lines});
        if (ends) overlay_push(out, (Overlay){OVERLAY_POINTS, OVERLAY_MARK_ROUND, 0, 0, 0, s->handle_ends, ends});
        s->chosen[0] = q->x, s->chosen[1] = q->y;
        overlay_push(out, (Overlay){OVERLAY_POINTS, OVERLAY_MARK_FILLED, 0, 0, 0, s->chosen, 1});
    }
    px_path_release(path);
}

static void destroy(void *state) {
    DirectState *s = state;
    drop_work(s);
    free(s->outline);
    free(s->anchors);
    free(s->handles);
    free(s->handle_ends);
}

const ToolOps tool_direct_ops = {
    .state_size = sizeof(DirectState),
    .press = press,
    .drag = drag,
    .release = release,
    .cancel = cancel,
    .overlay = overlay,
    .destroy = destroy,
    .key = key,
    .deactivate = deactivate,
};
