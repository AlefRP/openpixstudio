#include "editor/edit_ops.h"
#include "editor/edit_multi.h"
#include "editor/edit_insert.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Documento ativo, ou NULL. Quase toda operação começa por aqui. */
static Session *active(Editor *ed) { return editor_session(ed); }

/* ---------------------------------------------------------------------------
 * Histórico
 * ------------------------------------------------------------------------- */

static void after_restore(Editor *ed) {
    ed->crop.active = false;
    ed->last_paint_valid = false;
    editor_tool_reset(ed); /* um polígono em construção não sobrevive à troca de estado */
}

void edit_undo(Editor *ed) {
    Session *s = active(ed);
    if (s && session_undo(s)) after_restore(ed);
}

void edit_redo(Editor *ed) {
    Session *s = active(ed);
    if (s && session_redo(s)) after_restore(ed);
}

void edit_goto_state(Editor *ed, int index) {
    Session *s = active(ed);
    if (s && session_goto(s, index)) after_restore(ed);
}

/* ---------------------------------------------------------------------------
 * Área de transferência e preenchimento
 * ------------------------------------------------------------------------- */

/* Troca o conteúdo da área de transferência; assume a referência de `pixels`. */
static void set_clipboard(Editor *ed, PxRaster *pixels, int x, int y, bool external) {
    px_raster_release(ed->clipboard);
    ed->clipboard = pixels;
    ed->clip_x = x;
    ed->clip_y = y;
    ed->clip_external = external;
    ed->clip_serial++;
}

void edit_copy(Editor *ed, bool cut) {
    Session *s = active(ed);
    if (!s || ed->dragging || ed->preview.active) return;
    if (px_doc_active_layer(s->doc)->kind != PX_LAYER_RASTER) {
        editor_status(ed, "Use Copiar mesclado para copiar grupos e ajustes.");
        return;
    }
    if (cut && !editor_require_unlocked(ed)) return;
    PxRect area;
    PxRaster *r = px_copy_selection(s->doc, &area);
    if (cut) editor_flush_pending(ed);
    set_clipboard(ed, r, area.x, area.y, false);
    if (cut) {
        PxRect dirty;
        if (px_erase_selection(s->doc, &dirty)) session_commit_area(s, "Recortar", dirty);
        else editor_require_unlocked(ed);
    }
    editor_status(ed, "%s: %d × %d px", cut ? "Recortado" : "Copiado", r->width, r->height);
}

void edit_copy_merged(Editor *ed) {
    Session *s = active(ed);
    if (!s || ed->dragging || ed->preview.active) return;
    PxRect area;
    PxRaster *r = px_copy_merged(s->doc, &area);
    set_clipboard(ed, r, area.x, area.y, false);
    editor_status(ed, "Copiado (mesclado): %d × %d px", r->width, r->height);
}

bool edit_clipboard_set(Editor *ed, const uint8_t *data, size_t length, size_t stride, int width, int height) {
    const char *problem = edit_rgba_check(data, length, stride, width, height);
    PxRaster *pixels = problem ? NULL : edit_rgba_copy(data, stride, width, height);
    if (!pixels) {
        editor_status(ed, "%s", problem ? problem : "Não há memória suficiente para a imagem da área de transferência.");
        return false;
    }
    set_clipboard(ed, pixels, 0, 0, true);
    return true;
}

void edit_paste(Editor *ed) {
    if (!ed->clipboard || ed->dragging || ed->preview.active) return;
    Session *s = active(ed);
    if (!s) { /* sem documento: cria um do tamanho do conteúdo */
        PxDocument *d = px_doc_new_empty(ed->clipboard->width, ed->clipboard->height);
        px_doc_push_layer(d, px_raster_retain(ed->clipboard), 0, 0, "Colado");
        editor_add_session(ed, d, NULL, "Colado", "Colar");
        return;
    }
    PxDocument *d = s->doc;
    int x = ed->clip_x, y = ed->clip_y;
    PxRect where = px_rect(x, y, ed->clipboard->width, ed->clipboard->height);
    /* conteúdo de outro programa não tem "lugar de origem"; o de outro documento pode cair fora deste */
    if (ed->clip_external || px_rect_is_empty(px_rect_intersect(where, px_doc_rect(d)))) {
        x = (d->width - ed->clipboard->width) / 2;
        y = (d->height - ed->clipboard->height) / 2;
    }
    editor_flush_pending(ed);
    px_doc_add_layer_with_pixels(d, px_raster_retain(ed->clipboard), x, y, "Colado");
    session_commit(s, "Colar");
}

void edit_fill(Editor *ed, bool with_background) {
    Session *s = active(ed);
    if (!s) return;
    PxRect dirty;
    if (px_fill_mask(s->doc, NULL, with_background ? ed->ts.bg : ed->ts.fg, 1.0f, &dirty))
        session_commit_area(s, "Preencher", dirty);
    else
        editor_require_unlocked(ed);
}

void edit_clear(Editor *ed) {
    Session *s = active(ed);
    if (!s) return;
    PxRect dirty;
    if (px_erase_selection(s->doc, &dirty)) session_commit_area(s, "Apagar", dirty);
    else editor_require_unlocked(ed);
}

/* ---------------------------------------------------------------------------
 * Imagem
 * ------------------------------------------------------------------------- */

static void commit_resized(Session *s, const char *label) {
    s->fit_pending = true;
    session_commit(s, label);
}

void edit_rotate(Editor *ed, int quarter_turns_cw) {
    Session *s = active(ed);
    if (!s) return;
    int q = ((quarter_turns_cw % 4) + 4) % 4;
    px_doc_rotate(s->doc, q);
    const char *label = q == 1 ? "Girar 90° horário" : q == 3 ? "Girar 90° anti-horário" : "Girar 180°";
    if (q % 2) commit_resized(s, label);
    else session_commit(s, label);
}

void edit_flip(Editor *ed, bool horizontal) {
    Session *s = active(ed);
    if (!s) return;
    px_doc_flip(s->doc, horizontal);
    session_commit(s, horizontal ? "Espelhar horizontal" : "Espelhar vertical");
}

void edit_crop_to_selection(Editor *ed) {
    Session *s = active(ed);
    PxRect r;
    if (!s || !px_doc_selection_bounds(s->doc, &r)) return;
    px_doc_crop(s->doc, r);
    commit_resized(s, "Cortar");
}

void edit_crop_apply(Editor *ed) {
    Session *s = active(ed);
    if (!s || !ed->crop.active) return;
    ed->crop.active = false;
    if (ed->crop.rect.w < 1 || ed->crop.rect.h < 1) return;
    px_doc_crop(s->doc, ed->crop.rect);
    commit_resized(s, "Cortar");
}

void edit_crop_cancel(Editor *ed) { ed->crop.active = false; }

void edit_resize_image(Editor *ed, int width, int height, PxResample filter) {
    Session *s = active(ed);
    if (!s || (width == s->doc->width && height == s->doc->height)) return;
    px_doc_resize_image(s->doc, width, height, filter);
    commit_resized(s, "Tamanho da imagem");
}

void edit_resize_canvas(Editor *ed, int width, int height, int anchor_x, int anchor_y) {
    Session *s = active(ed);
    if (!s || (width == s->doc->width && height == s->doc->height)) return;
    px_doc_resize_canvas(s->doc, width, height, anchor_x, anchor_y);
    commit_resized(s, "Tamanho da tela");
}

/* ---------------------------------------------------------------------------
 * Camadas
 * ------------------------------------------------------------------------- */

static PxLayer *layer_at(Session *s, int index) {
    return (s && index >= 0 && index < s->doc->layer_count) ? &s->doc->layers[index] : NULL;
}

void edit_layer_new(Editor *ed) {
    Session *s = active(ed);
    if (!s) return;
    px_doc_add_layer(s->doc, NULL);
    session_commit(s, "Nova camada");
}

void edit_layer_duplicate(Editor *ed) {
    Session *s = active(ed);
    if (!s) return;
    if(px_doc_duplicate_layer(s->doc, s->doc->active)>=0) session_commit(s, "Duplicar camada");
}

void edit_layer_raise(Editor *ed) {
    Session *s = active(ed);
    if (s && px_doc_move_layer(s->doc, s->doc->active, s->doc->active + 1)) session_commit(s, "Subir camada");
}

void edit_layer_lower(Editor *ed) {
    Session *s = active(ed);
    if (s && px_doc_move_layer(s->doc, s->doc->active, s->doc->active - 1)) session_commit(s, "Descer camada");
}

void edit_layer_merge_down(Editor *ed) {
    Session *s = active(ed);
    if (s && px_doc_merge_down(s->doc, s->doc->active)) session_commit(s, "Mesclar abaixo");
}

void edit_flatten(Editor *ed) {
    Session *s = active(ed);
    if (!s) return;
    px_doc_flatten(s->doc);
    session_commit(s, "Achatar imagem");
}

void edit_layer_flip(Editor *ed, bool horizontal) {
    Session *s = active(ed);
    if (!s) return;
    if (px_doc_flip_layer(s->doc, s->doc->active, horizontal)) session_commit(s, "Espelhar camada");
    else editor_require_unlocked(ed);
}

void edit_layer_select(Editor *ed, int index) {
    edit_layer_pick(ed, index, ED_PICK_ONLY); /* clique simples: só ela, sem as escolhidas */
}

void edit_layer_set_visible(Editor *ed, int index, bool visible) {
    Session *s = active(ed);
    PxLayer *l = layer_at(s, index);
    if (!l || l->visible == visible) return;
    l->visible = visible;
    session_commit(s, visible ? "Mostrar camada" : "Ocultar camada");
}

void edit_layer_set_locked(Editor *ed, int index, bool locked) {
    Session *s = active(ed);
    PxLayer *l = layer_at(s, index);
    if (!l || l->locked == locked) return;
    l->locked = locked;
    session_commit(s, locked ? "Bloquear camada" : "Desbloquear camada");
}

void edit_layer_set_blend(Editor *ed, int index, PxBlendMode mode) {
    Session *s = active(ed);
    PxLayer *l = layer_at(s, index);
    if (!l || l->blend == mode) return;
    l->blend = mode;
    session_commit(s, "Modo de mesclagem");
}

void edit_layer_set_opacity(Editor *ed, int index, float opacity) {
    Session *s = active(ed);
    PxLayer *l = layer_at(s, index);
    opacity = px_clamp01(opacity);
    if (!l || l->opacity == opacity) return;
    l->opacity = opacity;
    session_invalidate_all(s);
    ed->pending_label = "Opacidade da camada";
}

void edit_layer_rename(Editor *ed, int index, const char *name) {
    Session *s = active(ed);
    PxLayer *l = layer_at(s, index);
    if (!l || !name[0] || strcmp(l->name, name) == 0) return;
    px_strlcpy(l->name, name, sizeof l->name);
    session_commit(s, "Renomear camada");
}

void edit_nudge_layer(Editor *ed, int dx, int dy) {
    edit_layers_nudge(ed, dx, dy); /* a ativa, as escolhidas e as vinculadas (especificacao/21) */
}

void edit_layer_delete(Editor *ed) {
    edit_layers_delete(ed); /* a ativa e as escolhidas */
}

/* ---------------------------------------------------------------------------
 * Seleção e efeitos
 * ------------------------------------------------------------------------- */

void edit_select_all(Editor *ed) {
    Session *s = active(ed);
    if (!s) return;
    px_doc_select_all(s->doc);
    session_commit(s, "Selecionar tudo");
}

void edit_deselect(Editor *ed) {
    Session *s = active(ed);
    if (!s || !s->doc->selection) return;
    px_doc_deselect(s->doc);
    session_commit(s, "Desmarcar");
}

void edit_invert_selection(Editor *ed) {
    Session *s = active(ed);
    if (!s) return;
    px_doc_invert_selection(s->doc);
    session_commit(s, "Inverter seleção");
}

void edit_apply_effect(Editor *ed, PxEffectKind kind) {
    Session *s = active(ed);
    if (!s || !editor_require_unlocked(ed)) return;
    PxDocument *d = s->doc;
    PxRaster *original = px_raster_retain(px_doc_active_layer(d)->pixels);
    PxEffect e;
    px_effect_init(&e, kind);
    e.fg = ed->ts.fg;
    e.bg = ed->ts.bg;
    bool ok = px_effect_apply(d, d->active, original, &e);
    px_raster_release(original);
    if (ok) session_commit(s, px_effect_name(kind));
}

bool edit_color_lookup(Editor *ed, float amount) {
    Session *s = active(ed);
    if (!s || !ed->lut) return false;
    if (!isfinite(amount) || amount < 0.0f || amount > 1.0f) return false;
    if (ed->dragging || ed->preview.active || ed->liquify.active) {
        editor_status(ed, "Conclua a operação atual antes de aplicar a consulta de cores.");
        return false;
    }
    if (!editor_require_unlocked(ed)) return false;
    PxDocument *d = s->doc;
    if (!px_layer_accepts_pixels(px_doc_active_layer(d))) {
        editor_status(ed, "A consulta de cores muda pixels: escolha uma camada de pixels.");
        return false;
    }
    PxRaster *original = px_raster_retain(px_doc_active_layer(d)->pixels);
    const bool ok = px_lut_apply_layer(d, d->active, original, ed->lut, amount);
    px_raster_release(original);
    if (ok) session_commit(s, "Consulta de cores");
    return ok;
}

/* ---------------------------------------------------------------------------
 * Vista, cores e pincel
 * ------------------------------------------------------------------------- */

void edit_zoom(Editor *ed, int direction) {
    Session *s = active(ed);
    if (s) view_zoom_step(&s->view, direction, ed->viewport_w * 0.5f, ed->viewport_h * 0.5f);
}

void edit_zoom_fit(Editor *ed) {
    Session *s = active(ed);
    if (s) view_fit(&s->view, ed->viewport_w, ed->viewport_h, s->doc->width, s->doc->height, 24.0f, false);
}

void edit_zoom_actual(Editor *ed) {
    Session *s = active(ed);
    if (s) view_set_zoom(&s->view, 1.0f, ed->viewport_w * 0.5f, ed->viewport_h * 0.5f);
}

void edit_default_colors(Editor *ed) {
    ed->ts.fg = px_rgba(0, 0, 0, 255);
    ed->ts.bg = px_rgba(255, 255, 255, 255);
}

void edit_swap_colors(Editor *ed) {
    PxColor8 t = ed->ts.fg;
    ed->ts.fg = ed->ts.bg;
    ed->ts.bg = t;
}

void edit_resize_brush(Editor *ed, int direction) {
    PxBrush *b = editor_brush(ed, ed->tool);
    if (!b) return;
    float s = b->size;
    float step = s < 10 ? 1.0f : s < 50 ? 5.0f : s < 100 ? 10.0f : 25.0f;
    b->size = px_clampf(s + step * (float)direction, 1.0f, 1000.0f);
}
