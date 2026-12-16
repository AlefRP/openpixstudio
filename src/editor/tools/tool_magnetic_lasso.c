/*
 * tool_magnetic_lasso.c — Laço magnético (especificacao/19): o contorno segue as
 * bordas da imagem visível entre os cliques.
 *
 * O primeiro clique põe a primeira âncora. Com o botão solto, o trecho do último
 * ponto fixo até o ponteiro é recalculado pelo caminho de menor custo sobre as
 * bordas (core/px_livewire.h); quando o trecho passa da distância dada pela
 * frequência, a ferramenta fixa sozinha uma âncora no meio dele. Cada clique
 * fixa uma âncora; clicar sobre a primeira âncora, clicar duas vezes no mesmo
 * ponto ou Enter fecha o contorno. Esc abandona e Backspace/Delete tiram a
 * última âncora. Trocar de ferramenta ou de documento abandona o contorno.
 */
#include "core/px_composite.h"
#include "core/px_livewire.h"
#include "editor/tools/tool_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Distância, em pixels de tela, que conta como "o mesmo ponto". */
#define CLOSE_DISTANCE 5.0f

typedef struct MagneticState {
    PxSelOp op;
    PxLiveWire wire; /* bordas da imagem visível, calculadas no primeiro clique */
    float *points;   /* contorno fixado: x0, y0, x1, y1, ... */
    int count, cap;
    int *anchors; /* índice, em points, de cada âncora */
    int anchor_count, anchor_cap;
    float *live; /* trecho da última âncora até o ponteiro */
    int live_count;
} MagneticState;

static void add_point(MagneticState *s, float x, float y) {
    if (s->count == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 256;
        s->points = px_realloc(s->points, (size_t)s->cap * 2u * sizeof(float));
    }
    s->points[s->count * 2] = x;
    s->points[s->count * 2 + 1] = y;
    s->count++;
}

static void add_anchor(MagneticState *s) {
    if (s->anchor_count == s->anchor_cap) {
        s->anchor_cap = s->anchor_cap ? s->anchor_cap * 2 : 32;
        s->anchors = px_realloc(s->anchors, (size_t)s->anchor_cap * sizeof(int));
    }
    s->anchors[s->anchor_count++] = s->count - 1;
}

static void clear_live(MagneticState *s) {
    free(s->live);
    s->live = NULL;
    s->live_count = 0;
}

static void reset(MagneticState *s) {
    clear_live(s);
    px_livewire_free(&s->wire);
    s->count = 0;
    s->anchor_count = 0;
}

/* Distância entre âncoras automáticas, em px da imagem: frequência 100 = 10 px, 0 = 200 px. */
static float auto_spacing(const Editor *ed) {
    return 10.0f + (float)(100 - px_clampi(ed->ts.lasso_frequency, 0, 100)) * 1.9f;
}

static void snap_point(const Editor *ed, const MagneticState *s, float x, float y, int *px, int *py) {
    px_livewire_snap(&s->wire, x, y, (int)lroundf(px_clampf(ed->ts.lasso_width, 1.0f, 256.0f)), ed->ts.lasso_contrast,
                     px, py);
}

/* Recalcula o trecho da última âncora até (x, y); sem caminho (longe demais), uma reta. */
static void update_live(const Editor *ed, MagneticState *s, float x, float y) {
    clear_live(s);
    if (s->count == 0) return;
    int tx, ty;
    snap_point(ed, s, x, y, &tx, &ty);
    const float *last = &s->points[(s->count - 1) * 2];
    const int margin = (int)lroundf(px_clampf(ed->ts.lasso_width, 1.0f, 256.0f)) + 8;
    s->live_count = px_livewire_path(&s->wire, (int)floorf(last[0]), (int)floorf(last[1]), tx, ty, margin,
                                     ed->ts.lasso_contrast, &s->live);
    if (s->live_count == 0) {
        s->live = px_malloc(4 * sizeof(float));
        s->live[0] = last[0];
        s->live[1] = last[1];
        s->live[2] = (float)tx + 0.5f;
        s->live[3] = (float)ty + 0.5f;
        s->live_count = 2;
    }
}

/* Fixa os primeiros `n` pontos do trecho vivo (o primeiro repete a última âncora) e põe uma âncora no fim. */
static void commit_live(MagneticState *s, int n) {
    n = px_mini(n, s->live_count);
    for (int i = 1; i < n; ++i) add_point(s, s->live[i * 2], s->live[i * 2 + 1]);
    if (n > 1) add_anchor(s);
    clear_live(s);
}

static void finish(Editor *ed, MagneticState *s) {
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    if (s->count >= 3) {
        PxMask *m = px_mask_new(d->width, d->height);
        px_mask_fill_polygon(m, s->points, s->count);
        editor_flush_pending(ed);
        px_doc_apply_selection(d, m, s->op);
        session_commit(ses, "Laço magnético");
    }
    reset(s);
}

/* Fecha pelo caminho das bordas até a primeira âncora. */
static void close_path(Editor *ed, MagneticState *s) {
    if (s->count >= 2) {
        update_live(ed, s, s->points[0], s->points[1]);
        commit_live(s, s->live_count);
    }
    finish(ed, s);
}

static bool near_point(const Editor *ed, const float *p, const PointerEvent *e) {
    const float zoom = editor_session(ed)->view.zoom;
    return fabsf(e->x - p[0]) * zoom <= CLOSE_DISTANCE && fabsf(e->y - p[1]) * zoom <= CLOSE_DISTANCE;
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    MagneticState *s = state;
    if (s->count == 0) {
        PxDocument *d = editor_session(ed)->doc;
        PxRaster *visible = px_composite(d);
        bool ok = px_livewire_init(&s->wire, visible);
        px_raster_release(visible);
        if (!ok) return false;
        s->op = tool_selection_op(ed, e->mods);
        int x, y;
        snap_point(ed, s, e->x, e->y, &x, &y);
        add_point(s, (float)x + 0.5f, (float)y + 0.5f);
        add_anchor(s);
        return false;
    }
    if (s->count >= 3 && near_point(ed, &s->points[0], e)) {
        close_path(ed, s);
    } else if (near_point(ed, &s->points[(s->count - 1) * 2], e)) {
        finish(ed, s); /* segundo clique no mesmo ponto: fecha com uma reta até o início */
    } else {
        update_live(ed, s, e->x, e->y);
        commit_live(s, s->live_count);
    }
    return false;
}

static void hover(Editor *ed, void *state, const PointerEvent *e) {
    MagneticState *s = state;
    if (s->count == 0) return;
    update_live(ed, s, e->x, e->y);
    /* trecho longo demais: âncora automática a três quartos dele, e recalcula o resto */
    const float spacing = auto_spacing(ed);
    for (int guard = 0; guard < 64 && s->live_count > 2; ++guard) {
        float length = 0.0f;
        for (int i = 1; i < s->live_count; ++i)
            length += hypotf(s->live[i * 2] - s->live[i * 2 - 2], s->live[i * 2 + 1] - s->live[i * 2 - 1]);
        if (length <= spacing) break;
        commit_live(s, s->live_count * 3 / 4);
        update_live(ed, s, e->x, e->y);
    }
}

static bool key(Editor *ed, void *state, int key_code, int mods) {
    MagneticState *s = state;
    if (s->count == 0 || (mods & (ED_MOD_CTRL | ED_MOD_ALT))) return false;
    switch (key_code) {
    case ED_KEY_ENTER:
    case ED_KEY_KP_ENTER: close_path(ed, s); return true;
    case ED_KEY_ESCAPE: reset(s); return true;
    case ED_KEY_BACKSPACE:
    case ED_KEY_DELETE:
        if (s->anchor_count <= 1) {
            reset(s);
        } else {
            s->anchor_count--;
            s->count = s->anchors[s->anchor_count - 1] + 1;
            clear_live(s);
            if (ed->hovering) update_live(ed, s, ed->hover_x, ed->hover_y);
        }
        return true;
    default: return false;
    }
}

static void deactivate(Editor *ed, void *state) {
    (void)ed;
    reset(state);
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)ed;
    (void)dragging;
    const MagneticState *s = state;
    if (s->count == 0) return;
    if (s->count > 1) overlay_push(out, (Overlay){OVERLAY_PATH, 0, 0, 0, 0, s->points, s->count});
    if (s->live_count > 1) overlay_push(out, (Overlay){OVERLAY_PATH, 0, 0, 0, 0, s->live, s->live_count});
    const float *first = s->points;
    overlay_push(out, (Overlay){OVERLAY_RECT, first[0] - 2, first[1] - 2, first[0] + 2, first[1] + 2, NULL, 0});
}

static void destroy(void *state) {
    MagneticState *s = state;
    reset(s);
    free(s->points);
    free(s->anchors);
}

const ToolOps tool_magnetic_lasso_ops = {
    .state_size = sizeof(MagneticState),
    .press = press,
    .overlay = overlay,
    .destroy = destroy,
    .key = key,
    .deactivate = deactivate,
    .hover = hover,
};
