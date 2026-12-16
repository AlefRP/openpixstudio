#include "editor/edit_style.h"

/* Sessão e camada que aceitam estilo; NULL com o motivo na barra de status. */
static Session *styled_layer(Editor *ed, int index) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de continuar.");
        return NULL;
    }
    if (index < 0 || index >= s->doc->layer_count) return NULL;
    const PxLayer *l = &s->doc->layers[index];
    if (l->kind == PX_LAYER_ADJUSTMENT) {
        editor_status(ed, "Camadas de ajuste não têm estilo.");
        return NULL;
    }
    if (px_doc_layer_locked(s->doc, index)) {
        editor_status(ed, "A camada \"%s\" está bloqueada.", l->name);
        return NULL;
    }
    return s;
}

static bool same_style(const PxLayerStyle *a, const PxLayerStyle *b) {
    bool on_a = px_style_active(a), on_b = px_style_active(b);
    return on_a == on_b && (!on_a || px_style_equal(a, b));
}

bool edit_layer_style_set(Editor *ed, int index, const PxLayerStyle *style) {
    if (ed->style_preview.active) edit_layer_style_end(ed, false);
    Session *s = styled_layer(ed, index);
    if (!s || same_style(s->doc->layers[index].style, style)) return false;
    editor_flush_pending(ed);
    px_doc_set_style(s->doc, index, style);
    session_commit(s, px_style_active(style) ? "Estilo de camada" : "Limpar estilo de camada");
    return true;
}

bool edit_layer_style_preview(Editor *ed, int index, const PxLayerStyle *style) {
    StylePreview *p = &ed->style_preview;
    Session *current = editor_session(ed);
    if (p->active && (!current || current->id != p->session_id || p->layer != index)) edit_layer_style_end(ed, false);
    Session *s = styled_layer(ed, index);
    if (!s) return false;
    PxLayer *l = &s->doc->layers[index];
    if (!p->active) {
        p->active = true;
        p->session_id = s->id;
        p->layer = index;
        p->had_style = px_style_active(l->style);
        if (p->had_style) p->before = *l->style;
    }
    if (same_style(l->style, style)) return true;
    px_doc_set_style(s->doc, index, style);
    session_invalidate_all(s);
    return true;
}

bool edit_layer_style_end(Editor *ed, bool commit) {
    StylePreview *p = &ed->style_preview;
    if (!p->active) return false;
    p->active = false;
    Session *s = editor_session(ed);
    if (!s || s->id != p->session_id || p->layer >= s->doc->layer_count) return false;
    const PxLayerStyle *before = p->had_style ? &p->before : NULL;
    if (same_style(s->doc->layers[p->layer].style, before)) return true;
    if (commit) {
        editor_flush_pending(ed);
        session_commit(s, px_style_active(s->doc->layers[p->layer].style) ? "Estilo de camada" : "Limpar estilo de camada");
    } else {
        px_doc_set_style(s->doc, p->layer, before);
        session_invalidate_all(s);
    }
    return true;
}

bool edit_layer_style_bake(Editor *ed, int index) {
    if (ed->style_preview.active) edit_layer_style_end(ed, false);
    Session *s = styled_layer(ed, index);
    if (!s) return false;
    const PxLayer *l = &s->doc->layers[index];
    if (!px_style_active(l->style)) {
        editor_status(ed, "A camada não tem estilo para rasterizar.");
        return false;
    }
    if (l->kind == PX_LAYER_GROUP) {
        editor_status(ed, "Para rasterizar o estilo de um grupo, mescle o grupo antes.");
        return false;
    }
    editor_flush_pending(ed);
    if (!px_doc_bake_style(s->doc, index)) {
        editor_status(ed, "Não foi possível rasterizar o estilo desta camada.");
        return false;
    }
    session_invalidate_all(s);
    session_commit(s, "Rasterizar estilo de camada");
    return true;
}
