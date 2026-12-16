/*
 * tool_quick_select.c — Seleção rápida (especificacao/19): pinte sobre a área e a
 * seleção cresce pelas cores parecidas, parando nas bordas.
 *
 * A seleção aparece enquanto o botão está pressionado e vira um estado do
 * histórico ao soltar. Com uma seleção já feita, o gesto sem modificador
 * acrescenta a ela (como o modo que a ferramenta assume depois do primeiro
 * traço); Alt subtrai.
 */
#include "core/px_select.h"
#include "editor/tools/tool_internal.h"

#include <math.h>

typedef struct QuickSelectState {
    PxSelOp op;
    PxRaster *source;  /* imagem de amostra */
    PxMask *seeds;     /* por onde o pincel passou */
    PxMask *before;    /* seleção antes do gesto */
    PxMask *work;      /* seleção mostrada durante o gesto; só a área alcançada muda */
    PxRect seed_box;   /* contém todas as sementes (cresce com o traço) */
    PxRect touched;    /* onde work pode diferir do valor inicial */
    PxRect before_bounds; /* limites da seleção de antes, quando before_nonempty */
    bool before_nonempty;
    float last_x, last_y;
    bool changed;
} QuickSelectState;

static void release_all(QuickSelectState *s) {
    px_raster_release(s->source);
    px_mask_release(s->seeds);
    px_mask_release(s->before);
    px_mask_release(s->work);
    s->source = NULL;
    s->seeds = s->before = s->work = NULL;
}

static float brush_width(const Editor *ed) { return px_maxf(1.0f, ed->ts.quick_select.size); }

/* Valor inicial de work: a seleção de antes nos modos que a preservam fora da área. */
static uint8_t initial(const QuickSelectState *s, size_t i) {
    return s->before && (s->op == PX_SEL_ADD || s->op == PX_SEL_SUBTRACT) ? s->before->data[i] : 0;
}

/* Mesma regra de px_mask_combine sobre a seleção de antes, pixel a pixel. */
static uint8_t combined(const QuickSelectState *s, size_t i, uint8_t region) {
    uint8_t before = s->before ? s->before->data[i] : 0;
    switch (s->op) {
    case PX_SEL_ADD: return before > region ? before : region;
    case PX_SEL_SUBTRACT: {
        uint8_t keep = (uint8_t)(255 - region);
        return before < keep ? before : keep;
    }
    case PX_SEL_INTERSECT: return before < region ? before : region;
    case PX_SEL_REPLACE: break;
    }
    return region;
}

/* `outer` contém `inner`? (retângulo vazio está contido em qualquer um) */
static bool rect_covers(PxRect outer, PxRect inner) {
    if (px_rect_is_empty(inner)) return true;
    return inner.x >= outer.x && inner.y >= outer.y &&
           inner.x + inner.w <= outer.x + outer.w && inner.y + inner.h <= outer.y + outer.h;
}

/*
 * Recalcula a região a partir de todas as sementes do gesto e mostra o resultado.
 * O crescimento só alcança as sementes + alcance, então só essa área de work é
 * reescrita; o resto continua com o valor inicial. A seleção não entra na imagem
 * composta (só na máscara rápida), então a imagem só é refeita nesse modo.
 */
static void update(Editor *ed, QuickSelectState *s) {
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    PxRect area;
    PxMask *region = px_select_grow_seeds_in(s->source, s->seeds, s->seed_box,
                                             px_maxf(brush_width(ed) * 2.0f, 32.0f), &area);
    if (!region) return;
    /* a referência do documento sai antes de escrever: work volta a ser exclusiva */
    px_mask_release(d->selection);
    d->selection = NULL;
    if (!s->work)
        s->work = s->before && (s->op == PX_SEL_ADD || s->op == PX_SEL_SUBTRACT) ? px_mask_clone(s->before)
                                                                                 : px_mask_new(d->width, d->height);
    px_mask_make_unique(&s->work);
    const size_t W = (size_t)d->width;
    /* O alcance é constante no gesto, então `area` só cresce: o laço de reversão
     * de touched\area era sempre vazio. Só o refaz se o alcance encolher. */
    if (!rect_covers(area, s->touched)) {
        for (int y = s->touched.y; y < s->touched.y + s->touched.h; ++y)
            for (int x = s->touched.x; x < s->touched.x + s->touched.w; ++x)
                if (!px_rect_contains(area, x, y))
                    s->work->data[(size_t)y * W + (size_t)x] = initial(s, (size_t)y * W + (size_t)x);
    }
    bool written = false;
    int wx0 = 0, wy0 = 0, wx1 = -1, wy1 = -1;
    for (int y = 0; y < area.h; ++y) {
        const int gy = area.y + y;
        uint8_t *wrow = s->work->data + (size_t)gy * W + (size_t)area.x;
        const uint8_t *rrow = region->data + (size_t)y * (size_t)area.w;
        for (int x = 0; x < area.w; ++x) {
            const size_t i = (size_t)gy * W + (size_t)(area.x + x);
            const uint8_t v = combined(s, i, rrow[x]);
            wrow[x] = v;
            if (!v) continue;
            const int gx = area.x + x;
            if (!written) {
                wx0 = wx1 = gx;
                wy0 = wy1 = gy;
                written = true;
            } else {
                wx0 = px_mini(wx0, gx);
                wx1 = px_maxi(wx1, gx);
                wy0 = px_mini(wy0, gy);
                wy1 = px_maxi(wy1, gy);
            }
        }
    }
    px_mask_release(region);
    /*
     * Limites exatos de work: dentro de `area` vale o combinado; fora, só a seleção
     * de antes (ADD/SUBTRACT) ou zero (REPLACE/INTERSECT). ADD nunca desliga um pixel
     * de antes, então a união das caixas é exata; em SUBTRACT, se a seleção de antes
     * não couber toda em `area`, os limites ficam para px_mask_bounds (a varredura).
     */
    const PxRect written_bounds =
        written ? px_rect(wx0, wy0, wx1 - wx0 + 1, wy1 - wy0 + 1) : px_rect(0, 0, 0, 0);
    PxRect bounds = written_bounds;
    bool has_bounds = true;
    bool nonempty = written;
    if (s->op == PX_SEL_ADD) {
        if (s->before_nonempty) {
            bounds = px_rect_union(s->before_bounds, written_bounds);
            nonempty = true;
        }
    } else if (s->op == PX_SEL_SUBTRACT && s->before_nonempty) {
        if (rect_covers(area, s->before_bounds)) { /* toda a seleção de antes foi reescrita */
            nonempty = written;
        } else { /* há pixels de antes fora de area, que ficam como estavam */
            nonempty = true;
            has_bounds = false;
        }
    }
    if (has_bounds) px_mask_set_bounds(s->work, nonempty ? bounds : px_rect(0, 0, 0, 0));
    else px_mask_invalidate(s->work);
    PxRect redraw = px_rect_union(s->touched, area);
    s->touched = area;
    d->selection = nonempty ? px_mask_retain(s->work) : NULL;
    s->changed = true;
    ses->selection_preview++;
    if (ses->quick_mask) session_invalidate(ses, redraw);
}

/* Caixa (recortada ao documento) que cobre o trecho pintado nas sementes. */
static void cover(QuickSelectState *s, const PxDocument *d, float x0, float y0, float x1, float y1, float width) {
    const float r = width * 0.5f + 2.0f, W = (float)d->width, H = (float)d->height;
    float left = px_clampf(fminf(x0, x1) - r, -1.0f, W + 1.0f), right = px_clampf(fmaxf(x0, x1) + r, -1.0f, W + 1.0f);
    float top = px_clampf(fminf(y0, y1) - r, -1.0f, H + 1.0f), bottom = px_clampf(fmaxf(y0, y1) + r, -1.0f, H + 1.0f);
    PxRect box = px_rect((int)floorf(left), (int)floorf(top), (int)ceilf(right) - (int)floorf(left) + 1,
                         (int)ceilf(bottom) - (int)floorf(top) + 1);
    box = px_rect_intersect(box, px_doc_rect(d));
    s->seed_box = px_rect_union(s->seed_box, box);
}

static void stroke_to(Editor *ed, QuickSelectState *s, float x, float y) {
    px_mask_fill_line(s->seeds, s->last_x, s->last_y, x, y, brush_width(ed));
    float r = brush_width(ed) * 0.5f;
    px_mask_fill_ellipse(s->seeds, tool_rect(x - r, y - r, x + r, y + r));
    cover(s, editor_session(ed)->doc, s->last_x, s->last_y, x, y, brush_width(ed));
    s->last_x = x;
    s->last_y = y;
    update(ed, s);
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    QuickSelectState *s = state;
    PxDocument *d = editor_session(ed)->doc;
    release_all(s);
    s->op = tool_selection_op(ed, e->mods);
    if (s->op == PX_SEL_REPLACE && d->selection) s->op = PX_SEL_ADD;
    s->source = tool_sample_source(d, ed->ts.quick_all_layers);
    s->seeds = px_mask_new(d->width, d->height);
    s->before = px_mask_retain(d->selection);
    s->before_nonempty = s->before && px_mask_bounds(s->before, &s->before_bounds);
    if (!s->before_nonempty) s->before_bounds = px_rect(0, 0, 0, 0);
    s->work = NULL;
    s->seed_box = s->touched = px_rect(0, 0, 0, 0);
    s->changed = false;
    s->last_x = e->x;
    s->last_y = e->y;
    stroke_to(ed, s, e->x, e->y);
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) {
    QuickSelectState *s = state;
    if (hypotf(e->x - s->last_x, e->y - s->last_y) < px_maxf(1.0f, brush_width(ed) * 0.1f)) return;
    stroke_to(ed, s, e->x, e->y);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    QuickSelectState *s = state;
    stroke_to(ed, s, e->x, e->y);
    if (s->changed) {
        editor_flush_pending(ed);
        session_commit(editor_session(ed), "Seleção rápida");
    }
    release_all(s);
}

/* Interrompido: a seleção volta a ser a de antes. */
static void cancel(Editor *ed, void *state) {
    QuickSelectState *s = state;
    Session *ses = editor_session(ed);
    if (s->changed) {
        px_mask_release(ses->doc->selection);
        ses->doc->selection = s->before ? px_mask_retain(s->before) : NULL;
        ses->selection_preview++;
        if (ses->quick_mask) session_invalidate_all(ses);
    }
    release_all(s);
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)state;
    (void)dragging;
    if (ed->hovering)
        overlay_push(out, (Overlay){OVERLAY_BRUSH, ed->hover_x, ed->hover_y, brush_width(ed) * 0.5f, 0, NULL, 0});
}

static void destroy(void *state) { release_all(state); }

const ToolOps tool_quick_select_ops = {
    .state_size = sizeof(QuickSelectState),
    .press = press,
    .drag = drag,
    .release = release,
    .cancel = cancel,
    .overlay = overlay,
    .destroy = destroy,
};
