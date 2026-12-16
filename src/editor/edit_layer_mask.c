#include "editor/edit_layer_mask.h"

#include <stdlib.h>

/*
 * Ordem de cada operação: (1) conferir se ela se aplica, sem mexer em nada;
 * (2) gravar a alteração contínua pendente, se houver — ela é outro estado do
 * histórico e tem de ser registrada ANTES de o documento mudar de novo;
 * (3) alterar o documento; (4) gravar o estado da operação.
 */

/* Sessão em que uma operação de camada pode começar, ou NULL (motivo na barra de status). */
static Session *ready_session(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de alterar a camada.");
        return NULL;
    }
    return s;
}

/* A camada ativa, exigindo que esteja desbloqueada e que tenha (ou não) máscara. */
static PxLayer *active_layer(Editor *ed, Session *s, bool want_mask) {
    PxLayer *l = px_doc_active_layer(s->doc);
    if (l->kind == PX_LAYER_GROUP || px_doc_layer_locked(s->doc,s->doc->active)) {
        editor_status(ed, "A camada \"%s\" está bloqueada.", l->name);
        return NULL;
    }
    if ((l->mask != NULL) != want_mask) {
        editor_status(ed, want_mask ? "A camada \"%s\" não tem máscara." : "A camada \"%s\" já tem máscara.", l->name);
        return NULL;
    }
    return l;
}

static bool commit(Editor *ed, Session *s, const char *label) {
    ed->last_paint_valid = false;
    session_commit(s, label);
    return true;
}

/* ---------------------------------------------------------------------------
 * Máscara da camada ativa
 * ------------------------------------------------------------------------- */

bool edit_layer_mask_add(Editor *ed, PxMaskInit init) {
    Session *s = ready_session(ed);
    if (!s || !active_layer(ed, s, false)) return false;
    editor_flush_pending(ed);
    px_layer_mask_add(s->doc, s->doc->active, init);
    return commit(ed, s, "Adicionar máscara de camada");
}

bool edit_layer_mask_remove(Editor *ed) {
    Session *s = ready_session(ed);
    if (!s || !active_layer(ed, s, true)) return false;
    editor_flush_pending(ed);
    px_layer_mask_remove(s->doc, s->doc->active);
    return commit(ed, s, "Excluir máscara de camada");
}

bool edit_layer_mask_apply(Editor *ed) {
    Session *s = ready_session(ed);
    if (!s) return false;
    PxLayer *l = active_layer(ed, s, true);
    if (!l) return false;
    if (l->source || l->smart || l->kind != PX_LAYER_RASTER) {
        editor_status(ed, "Rasterize a camada \"%s\" antes de aplicar a máscara.", l->name);
        return false;
    }
    editor_flush_pending(ed);
    px_layer_mask_apply(s->doc, s->doc->active);
    return commit(ed, s, "Aplicar máscara de camada");
}

bool edit_layer_mask_invert(Editor *ed) {
    Session *s = ready_session(ed);
    if (!s || !active_layer(ed, s, true)) return false;
    editor_flush_pending(ed);
    px_layer_mask_invert(s->doc, s->doc->active);
    return commit(ed, s, "Inverter máscara de camada");
}

bool edit_layer_mask_set_enabled(Editor *ed, bool enabled) {
    Session *s = ready_session(ed);
    if (!s) return false;
    PxLayer *l = active_layer(ed, s, true);
    if (!l || l->mask_enabled == enabled) return false;
    editor_flush_pending(ed);
    l->mask_enabled = enabled;
    return commit(ed, s, enabled ? "Ativar máscara de camada" : "Desativar máscara de camada");
}

bool edit_layer_mask_fill(Editor *ed, uint8_t value) {
    Session *s = ready_session(ed);
    if (!s || !active_layer(ed, s, true)) return false;
    editor_flush_pending(ed);
    px_layer_mask_fill(s->doc, s->doc->active, value, NULL);
    return commit(ed, s, "Preencher máscara de camada");
}

bool edit_layer_mask_to_selection(Editor *ed) {
    Session *s = ready_session(ed);
    if (!s) return false;
    if (!px_doc_active_layer(s->doc)->mask) {
        editor_status(ed, "A camada ativa não tem máscara.");
        return false;
    }
    editor_flush_pending(ed);
    px_doc_apply_selection(s->doc, px_layer_mask_as_selection(s->doc, s->doc->active), PX_SEL_REPLACE);
    return commit(ed, s, "Carregar máscara como seleção");
}

/* ---------------------------------------------------------------------------
 * Camadas
 * ------------------------------------------------------------------------- */

bool edit_layer_merge_visible(Editor *ed) {
    Session *s = ready_session(ed);
    if (!s) return false;
    int visible = 0;
    for (int i = 0; i < s->doc->layer_count; ++i) visible += s->doc->layers[i].visible ? 1 : 0;
    if (visible < 2) {
        editor_status(ed, "É preciso haver pelo menos duas camadas visíveis para mesclar.");
        return false;
    }
    editor_flush_pending(ed);
    px_doc_merge_visible(s->doc);
    return commit(ed, s, "Mesclar visíveis");
}

bool edit_layer_rasterize(Editor *ed) {
    Session *s = ready_session(ed);
    if (!s) return false;
    PxLayer *l = px_doc_active_layer(s->doc);
    if (!l->source && !l->smart && l->kind != PX_LAYER_FILL) return false;
    if (px_doc_layer_locked(s->doc, s->doc->active)) {
        editor_status(ed, "A camada \"%s\" está bloqueada.", l->name);
        return false;
    }
    editor_flush_pending(ed);
    px_layer_set_source(l, NULL);
    px_layer_set_smart(l, NULL); /* objeto inteligente: os pixels gerados ficam; o original sai */
    if (l->kind == PX_LAYER_FILL) { /* os pixels já gerados ficam; a especificação sai */
        px_fill_spec_clear(l->fill);
        free(l->fill);
        l->fill = NULL;
        px_path_release(l->path); /* forma: o recorte já está nos pixels */
        l->path = NULL;
        l->kind = PX_LAYER_RASTER;
    }
    return commit(ed, s, "Rasterizar camada");
}
