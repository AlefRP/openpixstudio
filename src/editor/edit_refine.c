#include "editor/edit_refine.h"

#include "core/px_composite.h"
#include "core/px_layer_mask.h"

/* Imagem que guia a borda, do tamanho do documento. */
static PxRaster *guide(const PxDocument *d, bool sample_all) {
    const PxLayer *l = &d->layers[d->active];
    if (sample_all || l->kind == PX_LAYER_GROUP || l->kind == PX_LAYER_ADJUSTMENT) return px_composite(d);
    return px_raster_crop(l->pixels, px_rect(-l->x, -l->y, d->width, d->height));
}

static Session *ready(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active || ed->style_preview.active) {
        editor_status(ed, "Conclua a operação atual antes de refinar a seleção.");
        return NULL;
    }
    return s;
}

static void show(Session *s) {
    ++s->selection_preview;
    session_invalidate_all(s); /* as vistas sobre preto, branco ou vermelho recompõem a tela */
}

static void forget(RefinePreview *p) {
    px_mask_release(p->original);
    p->original = NULL;
    p->active = false;
    p->view = EDIT_REFINE_VIEW_ANTS;
}

bool edit_refine_preview(Editor *ed, const PxRefineOptions *o, bool sample_all, EditRefineView view) {
    RefinePreview *p = &ed->refine_preview;
    Session *s = editor_session(ed);
    if (p->active && (!s || s->id != p->session_id)) edit_refine_end(ed, false, EDIT_REFINE_SELECTION);
    s = ready(ed);
    if (!s) return false;
    if (!px_refine_valid(o) || (unsigned)view >= EDIT_REFINE_VIEW_COUNT) {
        editor_status(ed, "Valores de refinamento fora da faixa.");
        return false;
    }
    if (!p->active) {
        if (!s->doc->selection) {
            editor_status(ed, "Faça uma seleção para refinar.");
            return false;
        }
        p->active = true;
        p->session_id = s->id;
        p->original = px_mask_retain(s->doc->selection);
    }
    PxRaster *image = guide(s->doc, sample_all);
    PxMask *refined = px_mask_refine(p->original, image, o);
    px_raster_release(image);
    if (!refined) return false;
    px_mask_release(s->doc->selection);
    s->doc->selection = refined;
    p->view = view;
    show(s);
    return true;
}

/* Seleção refinada → saída escolhida, no documento; false se a camada não aceita. */
static bool apply_output(Editor *ed, PxDocument *d, EditRefineOutput output) {
    if (output == EDIT_REFINE_SELECTION) {
        if (d->selection && px_mask_is_empty(d->selection)) px_doc_deselect(d);
        return true;
    }
    int index = d->active;
    PxLayer *l = &d->layers[index];
    if (l->kind == PX_LAYER_GROUP || l->kind == PX_LAYER_ADJUSTMENT || px_doc_layer_locked(d, index)) {
        editor_status(ed, "A camada \"%s\" não aceita máscara: a saída ficou como seleção.", l->name);
        return false;
    }
    if (output == EDIT_REFINE_NEW_LAYER) {
        const int original = index;
        index = px_doc_duplicate_layer(d, original);
        if (index < 0) return false;
        d->layers[original].visible = false;
        d->active = index;
    }
    if (d->layers[index].mask) px_layer_mask_remove(d, index);
    px_layer_mask_add(d, index, PX_MASK_FROM_SELECTION);
    px_doc_deselect(d);
    return true;
}

bool edit_refine_end(Editor *ed, bool commit, EditRefineOutput output) {
    RefinePreview *p = &ed->refine_preview;
    if (!p->active) return false;
    Session *s = editor_session(ed);
    if (!s || s->id != p->session_id) { /* o documento da prévia foi fechado ou trocado */
        forget(p);
        return false;
    }
    if (!commit || (unsigned)output >= EDIT_REFINE_OUTPUT_COUNT) {
        px_mask_release(s->doc->selection);
        s->doc->selection = p->original; /* a referência guardada volta para o documento */
        p->original = NULL;
        forget(p);
        show(s);
        return commit ? false : true;
    }
    forget(p);
    editor_flush_pending(ed);
    apply_output(ed, s->doc, output); /* camada que não aceita máscara: fica a seleção, com aviso */
    show(s);
    session_commit(s, "Refinar seleção");
    return true;
}

bool edit_selection_refine(Editor *ed, const PxRefineOptions *o, bool sample_all, EditRefineOutput output) {
    if ((unsigned)output >= EDIT_REFINE_OUTPUT_COUNT) return false;
    if (!edit_refine_preview(ed, o, sample_all, EDIT_REFINE_VIEW_ANTS)) {
        if (ed->refine_preview.active) edit_refine_end(ed, false, EDIT_REFINE_SELECTION);
        return false;
    }
    return edit_refine_end(ed, true, output);
}
