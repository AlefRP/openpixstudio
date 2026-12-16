#include "editor/edit_document.h"

#include <math.h>
#include <string.h>

/* Sessão livre para uma alteração do documento; NULL com o motivo na barra de status. */
static Session *ready(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de continuar.");
        return NULL;
    }
    return s;
}

static bool commit(Editor *ed, Session *s, const char *label) {
    editor_flush_pending(ed);
    session_commit(s, label);
    return true;
}

/* ---------------------------------------------------------------------------
 * Guias
 * ------------------------------------------------------------------------- */

bool edit_guide_add(Editor *ed, bool vertical, float position) {
    Session *s = ready(ed);
    if (!s) return false;
    if (s->doc->guide_count >= PX_GUIDES_MAX) {
        editor_status(ed, "Limite de %d guias por documento.", PX_GUIDES_MAX);
        return false;
    }
    if (!isfinite(position) || fabsf(position) > (float)PX_LAYER_OFFSET_LIMIT) {
        editor_status(ed, "Posição de guia inválida.");
        return false;
    }
    editor_flush_pending(ed);
    px_doc_add_guide(s->doc, vertical, position);
    session_commit(s, "Nova guia");
    return true;
}

bool edit_guide_move(Editor *ed, int index, float position) {
    Session *s = ready(ed);
    if (!s || index < 0 || index >= s->doc->guide_count) return false;
    if (!isfinite(position) || fabsf(position) > (float)PX_LAYER_OFFSET_LIMIT) {
        editor_status(ed, "Posição de guia inválida.");
        return false;
    }
    if (s->doc->guides[index].position == position) return false;
    editor_flush_pending(ed);
    px_doc_move_guide(s->doc, index, position);
    session_commit(s, "Mover guia");
    return true;
}

bool edit_guide_remove(Editor *ed, int index) {
    Session *s = ready(ed);
    if (!s || index < 0 || index >= s->doc->guide_count) return false;
    editor_flush_pending(ed);
    px_doc_remove_guide(s->doc, index);
    session_commit(s, "Excluir guia");
    return true;
}

bool edit_guides_clear(Editor *ed) {
    Session *s = ready(ed);
    if (!s) return false;
    if (!s->doc->guide_count) {
        editor_status(ed, "O documento não tem guias.");
        return false;
    }
    s->doc->guide_count = 0;
    return commit(ed, s, "Limpar guias");
}

/* ---------------------------------------------------------------------------
 * Canais alfa
 * ------------------------------------------------------------------------- */

static bool valid_channel(Editor *ed, const Session *s, int index) {
    if (index >= 0 && index < s->doc->channel_count) return true;
    editor_status(ed, "O canal escolhido não existe.");
    return false;
}

bool edit_channel_save(Editor *ed, int index, PxSelOp op, const char *name) {
    Session *s = ready(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    if (!d->selection) {
        editor_status(ed, "Faça uma seleção para salvar.");
        return false;
    }
    if ((unsigned)op > PX_SEL_INTERSECT) return false;
    if (index < 0) {
        if (d->channel_count >= PX_CHANNELS_MAX) {
            editor_status(ed, "Limite de %d canais por documento.", PX_CHANNELS_MAX);
            return false;
        }
        editor_flush_pending(ed);
        px_doc_add_channel(d, name, px_mask_clone(d->selection));
        session_commit(s, "Salvar seleção");
        return true;
    }
    if (!valid_channel(ed, s, index)) return false;
    PxChannel *c = &d->channels[index];
    PxMask *combined;
    if (op == PX_SEL_REPLACE) {
        combined = px_mask_clone(d->selection);
    } else {
        combined = px_mask_clone(c->mask);
        px_mask_combine(combined, d->selection, op);
    }
    editor_flush_pending(ed);
    px_mask_release(c->mask);
    c->mask = combined;
    session_commit(s, "Salvar seleção");
    return true;
}

bool edit_channel_load(Editor *ed, int index, PxSelOp op, bool invert) {
    Session *s = ready(ed);
    if (!s || !valid_channel(ed, s, index) || (unsigned)op > PX_SEL_INTERSECT) return false;
    PxDocument *d = s->doc;
    PxMask *m = px_mask_clone(d->channels[index].mask);
    if (invert) px_mask_invert(m);
    editor_flush_pending(ed);
    px_doc_apply_selection(d, m, op);
    session_commit(s, "Carregar seleção");
    if (!d->selection) editor_status(ed, "O canal carregado não deixou nada selecionado.");
    return true;
}

bool edit_channel_delete(Editor *ed, int index) {
    Session *s = ready(ed);
    if (!s || !valid_channel(ed, s, index)) return false;
    editor_flush_pending(ed);
    px_doc_remove_channel(s->doc, index);
    session_commit(s, "Excluir canal");
    return true;
}

bool edit_channel_rename(Editor *ed, int index, const char *name) {
    Session *s = ready(ed);
    if (!s || !valid_channel(ed, s, index) || !name || !name[0] ||
        strcmp(s->doc->channels[index].name, name) == 0)
        return false;
    px_strlcpy(s->doc->channels[index].name, name, sizeof s->doc->channels[index].name);
    return commit(ed, s, "Renomear canal");
}

/* ---------------------------------------------------------------------------
 * Máscara rápida e alvo do pincel
 * ------------------------------------------------------------------------- */

bool edit_quick_mask(Editor *ed, bool on) {
    Session *s = ready(ed);
    if (!s || s->quick_mask == on) return false;
    editor_flush_pending(ed);
    s->quick_mask = on;
    session_invalidate_all(s); /* a tinta vermelha entra ou sai da imagem mostrada */
    editor_status(ed, on ? "Máscara rápida: pinte de preto para tirar da seleção e de branco para acrescentar."
                         : "Máscara rápida desligada: a pintura virou a seleção.");
    return true;
}

bool edit_paint_target(Editor *ed, SessionPaintTarget target) {
    Session *s = ready(ed);
    if (!s || (unsigned)target > SESSION_TARGET_MASK) return false;
    if (target == SESSION_TARGET_MASK && !px_doc_active_layer(s->doc)->mask) {
        editor_status(ed, "A camada ativa não tem máscara para pintar.");
        return false;
    }
    s->paint_target = target;
    editor_status(ed, target == SESSION_TARGET_MASK ? "Pintando na máscara da camada." : "Pintando nos pixels da camada.");
    return true;
}

SessionPaintTarget edit_effective_paint_target(const Editor *ed) {
    const Session *s = editor_session(ed);
    if (!s || s->paint_target != SESSION_TARGET_MASK || !s->doc->layers[s->doc->active].mask)
        return SESSION_TARGET_PIXELS;
    return SESSION_TARGET_MASK;
}
