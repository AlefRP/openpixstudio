#include "editor/edit_selection.h"
#include "core/px_composite.h"

#include <math.h>
#include <string.h>

/* Dá para mexer na seleção agora? NULL, com o motivo na barra de status, quando não dá. */
static Session *check(Editor *ed, bool need_selection) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de modificar a seleção.");
        return NULL;
    }
    if (need_selection && !s->doc->selection) {
        editor_status(ed, "Não há seleção para modificar.");
        return NULL;
    }
    return s;
}

/*
 * Operações com um valor em pixels (raio, largura): exigem seleção e valor na
 * faixa. Com tudo conferido, grava antes a alteração contínua que estiver
 * pendente (ex.: opacidade arrastada): ela é outro estado do histórico e precisa
 * ser registrada ANTES de o documento mudar de novo.
 */
static Session *begin(Editor *ed, float amount) {
    Session *s = check(ed, true);
    if (!s) return NULL;
    if (!isfinite(amount) || amount < 0.1f || amount > EDIT_SELECTION_MAX_RADIUS) {
        editor_status(ed, "Use um valor entre 0,1 e %.0f pixels.", (double)EDIT_SELECTION_MAX_RADIUS);
        return NULL;
    }
    editor_flush_pending(ed);
    return s;
}

static bool finish(Editor *ed, Session *s, const char *label) {
    session_commit(s, label);
    if (!s->doc->selection) editor_status(ed, "A seleção ficou vazia e foi removida.");
    return true;
}

/* ---------------------------------------------------------------------------
 * Forma da seleção
 * ------------------------------------------------------------------------- */

bool edit_selection_feather(Editor *ed, float radius) {
    Session *s = begin(ed, radius);
    if (!s) return false;
    px_doc_feather_selection(s->doc, radius);
    return finish(ed, s, "Difusão da seleção");
}

bool edit_selection_expand(Editor *ed, float pixels) {
    Session *s = begin(ed, pixels);
    if (!s) return false;
    px_doc_grow_selection(s->doc, pixels);
    return finish(ed, s, "Expandir seleção");
}

bool edit_selection_contract(Editor *ed, float pixels) {
    Session *s = begin(ed, pixels);
    if (!s) return false;
    px_doc_grow_selection(s->doc, -pixels);
    return finish(ed, s, "Contrair seleção");
}

bool edit_selection_border(Editor *ed, float width) {
    Session *s = begin(ed, width);
    if (!s) return false;
    px_doc_border_selection(s->doc, width);
    return finish(ed, s, "Borda da seleção");
}

bool edit_selection_smooth(Editor *ed, float radius) {
    Session *s = begin(ed, radius);
    if (!s) return false;
    PxMask *smoothed = px_mask_clone(s->doc->selection);
    px_mask_smooth(smoothed, radius);
    px_doc_apply_selection(s->doc, smoothed, PX_SEL_REPLACE); /* vazia → sem seleção */
    return finish(ed, s, "Suavizar seleção");
}

/* ---------------------------------------------------------------------------
 * Reselecionar
 * ------------------------------------------------------------------------- */

/* Seleção mais recente do histórico, do estado atual para trás, que sirva neste documento. */
static PxMask *last_selection(const Session *s) {
    for (int i = s->history.current; i >= 0; --i) {
        PxMask *m = s->history.entries[i].state->selection;
        if (m && m->width == s->doc->width && m->height == s->doc->height) return m;
    }
    return NULL;
}

bool edit_selection_can_reselect(const Editor *ed) {
    const Session *s = editor_session(ed);
    return s && !s->doc->selection && last_selection(s) != NULL;
}

bool edit_selection_reselect(Editor *ed) {
    Session *s = check(ed, false);
    if (!s) return false;
    PxMask *previous = s->doc->selection ? NULL : last_selection(s);
    if (!previous) {
        editor_status(ed, s->doc->selection ? "Já existe uma seleção ativa."
                                            : "Não há seleção anterior para recuperar neste documento.");
        return false;
    }
    /* Flushing can evict the only history entry that owns this mask. */
    px_mask_retain(previous);
    editor_flush_pending(ed);
    px_doc_apply_selection(s->doc, previous, PX_SEL_REPLACE);
    return finish(ed, s, "Reselecionar");
}

/* ---------------------------------------------------------------------------
 * Seleções pelas cores
 * ------------------------------------------------------------------------- */

bool edit_selection_grow_similar(Editor *ed, bool contiguous) {
    Session *s = check(ed, true);
    if (!s) return false;
    PxDocument *d = s->doc;
    PxRaster *source = ed->ts.wand_all_layers ? px_composite(d) : px_layer_to_canvas(d, d->active);
    PxMask *grown = px_select_similar(source, d->selection, ed->ts.wand_tolerance, contiguous);
    px_raster_release(source);
    if (!grown) {
        editor_status(ed, "A seleção não tem pixels inteiros para servir de amostra.");
        return false;
    }
    editor_flush_pending(ed);
    px_doc_apply_selection(d, grown, PX_SEL_REPLACE);
    return finish(ed, s, contiguous ? "Aumentar seleção" : "Selecionar semelhante");
}

PxMask *edit_selection_color_range_mask(const Editor *ed, PxColorRangeKind kind, PxColor8 color, int fuzziness,
                                        bool invert) {
    const Session *s = editor_session(ed);
    if (!s || (unsigned)kind >= PX_RANGE_COUNT) return NULL;
    PxRaster *flat = px_composite(s->doc);
    PxMask *range = px_select_color_range(flat, kind, color, fuzziness, invert);
    px_raster_release(flat);
    if (range && s->doc->selection) px_mask_combine(range, s->doc->selection, PX_SEL_INTERSECT);
    return range;
}

bool edit_selection_color_range(Editor *ed, PxColorRangeKind kind, PxColor8 color, int fuzziness, bool invert) {
    Session *s = check(ed, false);
    if (!s) return false;
    PxMask *range = edit_selection_color_range_mask(ed, kind, color, fuzziness, invert);
    if (!range || px_mask_is_empty(range)) {
        px_mask_release(range);
        editor_status(ed, "Nenhum pixel entra nesse intervalo de cores; a seleção não mudou.");
        return false;
    }
    editor_flush_pending(ed);
    px_doc_apply_selection(s->doc, range, PX_SEL_REPLACE);
    return finish(ed, s, "Intervalo de cores");
}

bool edit_selection_from_mask(Editor *ed, const uint8_t *data, size_t length, int width, int height, PxSelOp op) {
    Session *s = check(ed, false);
    if (!s) return false;
    if ((unsigned)op > PX_SEL_INTERSECT) return false;
    if (!data || width != s->doc->width || height != s->doc->height ||
        length < (size_t)width * (size_t)height) {
        editor_status(ed, "A máscara precisa ter o tamanho do documento (%d × %d px).", s->doc->width,
                      s->doc->height);
        return false;
    }
    PxMask *mask = px_mask_new(width, height);
    if (!mask) {
        editor_status(ed, "Não há memória suficiente para a seleção.");
        return false;
    }
    memcpy(mask->data, data, (size_t)width * (size_t)height);
    editor_flush_pending(ed);
    px_doc_apply_selection(s->doc, mask, op);
    return finish(ed, s, "Seleção de máscara");
}
