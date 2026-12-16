/*
 * tool_paint.c — Pincel, Lápis, Borracha e as ferramentas que usam o mesmo motor de
 * traço: retoque (Superexposição, Subexposição, Esponja, Desfoque, Nitidez e Borrar),
 * Pincel do histórico, Borracha de fundo, Substituição de cor e Carimbo de padrão.
 * O motor do traço está no núcleo (core/px_paint.h); aqui só ligamos o mouse a ele.
 *
 * Alvos (especificacao/17): os pixels da camada; a máscara da camada, quando ela
 * é o alvo da sessão; ou a própria seleção, na máscara rápida. Numa máscara o
 * pincel e o lápis pintam a luminosidade da cor da frente e a borracha, a da
 * cor de fundo: máscaras são pintadas em tons de cinza. As demais só trabalham
 * nos pixels (especificacao/18 e 19) e não gravam estado quando nada muda.
 * Pincel, lápis e borracha seguem a simetria escolhida (eixos no centro da tela).
 */
#include "core/px_composite.h"
#include "editor/tools/tool_internal.h"

#include <math.h>

typedef struct PaintState {
    PxStroke stroke;
    const char *label; /* rótulo do estado no histórico */
    bool pixels_only; /* retoque e as ferramentas da leva 3b: só pixels, sem estado vazio */
    /* conteúdo de antes, para desfazer a preparação da camada se nada mudar */
    PxRaster *original;
    PxMask *original_mask;
    int original_x, original_y;
} PaintState;

typedef enum StrokeTarget { TARGET_PIXELS, TARGET_MASK, TARGET_REFUSED } StrokeTarget;

static bool is_pixels_only(ToolId tool) {
    return (tool >= TOOL_DODGE && tool <= TOOL_SMUDGE) || tool == TOOL_HISTORY_BRUSH || tool == TOOL_BG_ERASER ||
           tool == TOOL_COLOR_REPLACE || tool == TOOL_PATTERN_STAMP;
}

static bool is_symmetric(ToolId tool) { return tool == TOOL_BRUSH || tool == TOOL_PENCIL || tool == TOOL_ERASER; }

static uint8_t luma8(PxColor8 c) {
    return (uint8_t)px_clampi((int)lroundf(0.299f * c.r + 0.587f * c.g + 0.114f * c.b), 0, 255);
}

/* Começa o traço numa máscara quando a sessão pede; TARGET_PIXELS deixa a decisão para os pixels. */
static StrokeTarget begin_mask_stroke(Editor *ed, PaintState *s, const PxBrush *brush) {
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    const bool hard = ed->drag_tool == TOOL_PENCIL;
    const uint8_t value = luma8(ed->drag_tool == TOOL_ERASER ? ed->ts.bg : ed->ts.fg);
    if (ses->quick_mask) {
        if (!d->selection) px_doc_select_all(d); /* sem seleção, tudo está selecionado: o pincel tira daí */
        px_mask_make_unique(&d->selection);
        s->label = "Máscara rápida";
        return px_stroke_begin_mask(&s->stroke, d->selection, 0, 0, false, brush, hard, value) ? TARGET_MASK
                                                                                            : TARGET_REFUSED;
    }
    PxLayer *l = px_doc_active_layer(d);
    if (ses->paint_target != SESSION_TARGET_MASK || !l->mask) return TARGET_PIXELS;
    if (px_doc_layer_locked(d, d->active)) {
        editor_status(ed, "A camada \"%s\" está bloqueada.", l->name);
        return TARGET_REFUSED;
    }
    px_mask_make_unique(&l->mask);
    s->label = "Pintar máscara";
    return px_stroke_begin_mask(&s->stroke, l->mask, l->x, l->y, true, brush, hard, value) ? TARGET_MASK
                                                                                         : TARGET_REFUSED;
}

static PxPaintMode mode_for(ToolId tool) {
    switch (tool) {
    case TOOL_PENCIL: return PX_PAINT_PENCIL;
    case TOOL_ERASER: return PX_PAINT_ERASER;
    case TOOL_DODGE: return PX_PAINT_DODGE;
    case TOOL_BURN: return PX_PAINT_BURN;
    case TOOL_SPONGE: return PX_PAINT_SPONGE;
    case TOOL_BLUR: return PX_PAINT_BLUR;
    case TOOL_SHARPEN: return PX_PAINT_SHARPEN;
    case TOOL_SMUDGE: return PX_PAINT_SMUDGE;
    case TOOL_HISTORY_BRUSH: return PX_PAINT_HISTORY;
    case TOOL_BG_ERASER: return PX_PAINT_BG_ERASE;
    case TOOL_COLOR_REPLACE: return PX_PAINT_COLOR_REPLACE;
    case TOOL_PATTERN_STAMP: return PX_PAINT_PATTERN;
    default: return PX_PAINT_BRUSH;
    }
}

static void release_original(PaintState *s) {
    px_raster_release(s->original);
    px_mask_release(s->original_mask);
    s->original = NULL;
    s->original_mask = NULL;
}

static PxPaintOptions options_for(const Editor *ed) {
    const ToolSettings *t = &ed->ts;
    PxPaintOptions o = {.range = t->tone_range, .saturate = t->sponge_saturate, .finger = t->smudge_finger};
    if (ed->drag_tool == TOOL_BG_ERASER) {
        o.tolerance = t->bg_tolerance;
        o.contiguous = t->bg_contiguous;
        o.sample_once = t->bg_sample_once;
        o.protect_fg = t->bg_protect_fg;
    } else if (ed->drag_tool == TOOL_COLOR_REPLACE) {
        o.tolerance = t->replace_tolerance;
        o.contiguous = t->replace_contiguous;
        o.sample_once = t->replace_sample_once;
    }
    return o;
}

/*
 * Pincel do histórico: a mesma camada (pelo id) no estado de origem, do tamanho da tela.
 * Recusa se a tela mudou de tamanho ou se a camada não existia naquele estado.
 */
static PxRaster *history_source(Editor *ed) {
    Session *ses = editor_session(ed);
    const PxDocument *d = ses->doc, *state = ses->history.entries[session_history_source(ses)].state;
    if (state->width != d->width || state->height != d->height) {
        editor_status(ed, "O tamanho da tela mudou depois do estado de origem do histórico.");
        return NULL;
    }
    const PxLayer *l = &d->layers[d->active];
    int index = px_doc_find_layer(state, l->id);
    if (index < 0 || !px_layer_accepts_pixels(&state->layers[index])) {
        editor_status(ed, "O estado de origem do histórico não tem a camada \"%s\".", l->name);
        return NULL;
    }
    return px_layer_to_canvas(state, index);
}

/* Origem do pincel do histórico ou do carimbo de padrão (retida), com o canto em *x, *y. */
static bool stroke_source(Editor *ed, const PointerEvent *e, PxRaster **source, int *x, int *y) {
    *source = NULL;
    *x = *y = 0;
    if (ed->drag_tool == TOOL_HISTORY_BRUSH) return (*source = history_source(ed)) != NULL;
    if (ed->drag_tool != TOOL_PATTERN_STAMP) return true;
    PxRaster *pattern = editor_pattern(ed);
    if (!pattern) {
        editor_status(ed, "Defina um padrão antes: selecione uma área e use Editar > Definir padrão.");
        return false;
    }
    *source = px_raster_retain(pattern);
    if (!ed->ts.pattern_aligned) { /* desalinhado: o padrão recomeça em cada traço */
        *x = (int)floorf(e->x);
        *y = (int)floorf(e->y);
    }
    return true;
}

static bool begin_pixels(Editor *ed, PaintState *s, const PxBrush *brush, const PointerEvent *e) {
    if (!tool_pixels_only(ed)) return false;
    PxRaster *source;
    int source_x, source_y;
    if (!stroke_source(ed, e, &source, &source_x, &source_y)) return false;
    PxDocument *d = editor_session(ed)->doc;
    PxLayer *l = px_doc_active_layer(d);
    s->original = px_raster_retain(l->pixels);
    s->original_mask = px_mask_retain(l->mask);
    s->original_x = l->x;
    s->original_y = l->y;
    const PxPaintOptions options = options_for(ed);
    bool ok = px_stroke_begin_ex(&s->stroke, d, brush, mode_for(ed->drag_tool), ed->ts.fg, &options);
    if (ok) px_stroke_set_source(&s->stroke, source, source_x, source_y);
    else release_original(s);
    px_raster_release(source);
    s->label = tool_info(ed->drag_tool)->name;
    return ok;
}

/* O lápis trabalha no centro do pixel, para não "vazar" para o vizinho. */
static void snap(const Editor *ed, float *x, float *y) {
    if (ed->drag_tool == TOOL_PENCIL) {
        *x = floorf(*x) + 0.5f;
        *y = floorf(*y) + 0.5f;
    }
}

static void paint_to(Editor *ed, PaintState *s, float x, float y, float pressure) {
    Session *ses = editor_session(ed);
    snap(ed, &x, &y);
    px_stroke_to_pressure(&s->stroke, ses->doc, x, y, pressure);
    session_invalidate(ses, px_stroke_take_dirty(&s->stroke));
    ed->last_paint_x = x;
    ed->last_paint_y = y;
    ed->last_paint_valid = true;
}

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    PaintState *s = state;
    Session *ses = editor_session(ed);
    const PxBrush *brush = editor_brush(ed, ed->drag_tool);
    s->pixels_only = is_pixels_only(ed->drag_tool);
    if (s->pixels_only) {
        if (!begin_pixels(ed, s, brush, e)) return false;
    } else {
        StrokeTarget target = begin_mask_stroke(ed, s, brush);
        if (target == TARGET_REFUSED) return false;
        if (target == TARGET_PIXELS) {
            if (!editor_require_unlocked(ed) ||
                !px_stroke_begin(&s->stroke, ses->doc, brush, mode_for(ed->drag_tool), ed->ts.fg))
                return false;
            s->label = tool_info(ed->drag_tool)->name;
        }
    }
    px_stroke_set_lag(&s->stroke, tool_smoothing_radius(ed, brush));
    px_stroke_set_tip(&s->stroke, editor_tip_for(ed, brush));
    if (is_symmetric(ed->drag_tool))
        px_stroke_set_symmetry(&s->stroke, ed->ts.symmetry, ses->doc->width * 0.5f, ses->doc->height * 0.5f);
    /* Shift+clique: reta desde o último ponto pintado */
    if ((e->mods & ED_MOD_SHIFT) && ed->last_paint_valid)
        px_stroke_to(&s->stroke, ses->doc, ed->last_paint_x, ed->last_paint_y);
    paint_to(ed, s, e->x, e->y, e->pressure);
    return true;
}

static void drag(Editor *ed, void *state, const PointerEvent *e) { paint_to(ed, state, e->x, e->y, e->pressure); }

static void finish(Editor *ed, PaintState *s) {
    Session *ses = editor_session(ed);
    px_stroke_catch_up(&s->stroke, ses->doc);
    PxRect area = px_stroke_take_dirty(&s->stroke);
    if (s->pixels_only && !s->stroke.changed) {
        /* nada mudou: a camada volta como era (limites e máscara) e o histórico não muda */
        area = px_rect_union(area, s->stroke.touched);
        PxLayer *l = &ses->doc->layers[s->stroke.layer];
        px_layer_set_content(l, s->original, s->original_mask, s->original_x, s->original_y);
        s->original = NULL;
        s->original_mask = NULL;
        px_stroke_end(&s->stroke);
        session_invalidate(ses, area);
        return;
    }
    px_stroke_end(&s->stroke);
    release_original(s);
    session_commit_area(ses, s->label ? s->label : tool_info(ed->drag_tool)->name, area);
}

static void release(Editor *ed, void *state, const PointerEvent *e) {
    paint_to(ed, state, e->x, e->y, e->pressure);
    finish(ed, state);
}

/* Interrompido: o que já foi pintado fica, e entra no histórico. */
static void cancel(Editor *ed, void *state) { finish(ed, state); }

static void destroy(void *state) {
    PaintState *s = state;
    if (s->stroke.active) px_stroke_end(&s->stroke);
    release_original(s);
}

static void overlay(const Editor *ed, const void *state, bool dragging, OverlayList *out) {
    (void)state;
    (void)dragging;
    const ToolId tool = ed->dragging ? ed->drag_tool : ed->tool;
    const Session *ses = editor_session(ed);
    const int axes = is_symmetric(tool) && ses ? ed->ts.symmetry : 0;
    const float w = ses ? (float)ses->doc->width : 0.0f, h = ses ? (float)ses->doc->height : 0.0f;
    /* eixos da simetria: retângulos de largura zero viram linhas tracejadas */
    if (axes & PX_SYMMETRY_VERTICAL) overlay_push(out, (Overlay){OVERLAY_RECT, w * 0.5f, 0, w * 0.5f, h, NULL, 0});
    if (axes & PX_SYMMETRY_HORIZONTAL) overlay_push(out, (Overlay){OVERLAY_RECT, 0, h * 0.5f, w, h * 0.5f, NULL, 0});
    if (!ed->hovering) return;
    const float r = tool_brush(ed, tool)->size * 0.5f;
    for (int m = 0; m < 4; ++m) {
        const bool mx = m & 1, my = m & 2;
        if ((mx && !(axes & PX_SYMMETRY_VERTICAL)) || (my && !(axes & PX_SYMMETRY_HORIZONTAL))) continue;
        const float x = mx ? w - ed->hover_x : ed->hover_x, y = my ? h - ed->hover_y : ed->hover_y;
        overlay_push(out, (Overlay){OVERLAY_BRUSH, x, y, r, 0, NULL, 0});
    }
}

const ToolOps tool_paint_ops = {sizeof(PaintState), press, drag, release, cancel, overlay, destroy, NULL, NULL, NULL};
