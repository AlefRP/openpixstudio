#include "editor/edit_structure.h"

bool edit_group(Editor *ed, int operation, int target) {
    Session *s = editor_session(ed);
    if (!s || ed->modal || ed->dragging || ed->preview.active) return false;
    PxDocument *d = s->doc;
    if (px_doc_layer_locked(d, d->active)) return false;
    uint32_t parent = 0;
    if (operation == 2) {
        if (target < 0 || target >= d->layer_count || d->layers[target].kind != PX_LAYER_GROUP) return false;
        parent = d->layers[target].id;
    } else if (operation == 3) {
        int group = px_doc_find_layer(d, d->layers[d->active].parent_id);
        if (group < 0) return false;
        parent = d->layers[group].parent_id;
    }
    /* Try on a snapshot first so invalid operations preserve pending state too. */
    PxDocument *next = px_doc_snapshot(d);
    bool ok = false;
    if (operation == 0) ok = px_doc_group_layer(next, next->active) >= 0;
    else if (operation == 1) ok = px_doc_ungroup(next, next->active);
    else if (operation == 2 || operation == 3) ok = px_doc_reparent(next, next->active, parent);
    if (!ok) {
        px_doc_free(next);
        editor_status(ed, "Grupo incompatível, bloqueado ou com propriedades que precisam ser restauradas antes de desagrupar.");
        return false;
    }
    editor_flush_pending(ed);
    px_doc_free(d);
    s->doc = next;
    ed->last_paint_valid = false;
    session_commit(s, operation == 0 ? "Agrupar camada" : operation == 1 ? "Desagrupar" : "Mover para grupo");
    return true;
}
