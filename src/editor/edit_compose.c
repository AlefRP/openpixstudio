#include "editor/edit_compose.h"

#include <string.h>

/* Sessão livre para mudar a estrutura de camadas; NULL com o motivo na barra de status. */
static Session *ready(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de alterar as camadas.");
        return NULL;
    }
    return s;
}

static bool unlocked(Editor *ed, const PxDocument *d, int index) {
    if (!px_doc_layer_locked(d, index)) return true;
    editor_status(ed, "A camada \"%s\" está bloqueada.", d->layers[index].name);
    return false;
}

bool edit_layer_set_clipped(Editor *ed, int index, bool clipped) {
    Session *s = ready(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    if (index < 0 || index >= d->layer_count || d->layers[index].clipped == clipped || !unlocked(ed, d, index))
        return false;
    PxLayer *l = &d->layers[index];
    if (clipped) {
        l->clipped = true; /* pergunta ao documento qual seria a base */
        bool has_base = px_doc_clip_base(d, index) >= 0;
        l->clipped = false;
        if (!has_base) {
            editor_status(ed, "Não há camada de pixels, preenchimento ou grupo logo abaixo, no mesmo grupo, para servir de base.");
            return false;
        }
    }
    editor_flush_pending(ed);
    l->clipped = clipped;
    if (!clipped) /* as recortadas acima desta também se soltam */
        for (int i = index + 1; i < d->layer_count; ++i) {
            if (d->layers[i].parent_id != l->parent_id) continue;
            if (!d->layers[i].clipped) break;
            d->layers[i].clipped = false;
        }
    session_commit(s, clipped ? "Criar máscara de recorte" : "Liberar máscara de recorte");
    return true;
}

static bool valid_spec(Editor *ed, const PxFillSpec *spec) {
    if (spec && px_fill_spec_valid(spec)) return true;
    editor_status(ed, "Parâmetros de preenchimento inválidos.");
    return false;
}

bool edit_fill_layer_add(Editor *ed, const PxFillSpec *spec) {
    Session *s = ready(ed);
    if (!s || !valid_spec(ed, spec) || !unlocked(ed, s->doc, s->doc->active)) return false;
    editor_flush_pending(ed);
    px_doc_add_fill_layer(s->doc, spec, NULL);
    ed->last_paint_valid = false;
    session_commit(s, "Nova camada de preenchimento");
    return true;
}

static bool same_stops(const PxGradient *a, const PxGradient *b) {
    if (a->count != b->count) return false;
    for (int i = 0; i < a->count; ++i)
        if (a->stops[i].position != b->stops[i].position ||
            memcmp(a->stops[i].color, b->stops[i].color, sizeof a->stops[i].color) != 0)
            return false;
    return true;
}

static bool same_spec(const PxFillSpec *a, const PxFillSpec *b) {
    return a->kind == b->kind && a->gradient == b->gradient && a->reverse == b->reverse && a->angle == b->angle &&
           a->scale == b->scale && memcmp(a->color, b->color, sizeof a->color) == 0 &&
           memcmp(a->color2, b->color2, sizeof a->color2) == 0 && same_stops(&a->stops, &b->stops) &&
           a->pattern == b->pattern;
}

bool edit_fill_layer_set(Editor *ed, int index, const PxFillSpec *spec) {
    Session *s = ready(ed);
    if (!s || !valid_spec(ed, spec)) return false;
    PxDocument *d = s->doc;
    if (index < 0 || index >= d->layer_count || d->layers[index].kind != PX_LAYER_FILL) {
        editor_status(ed, "A camada escolhida não é uma camada de preenchimento.");
        return false;
    }
    if (!unlocked(ed, d, index) || same_spec(d->layers[index].fill, spec)) return false;
    editor_flush_pending(ed);
    px_doc_set_fill(d, index, spec);
    session_commit(s, "Editar preenchimento");
    return true;
}
