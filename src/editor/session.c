#include "editor/session.h"

#include "core/px_composite.h"

#include <stdlib.h>
#include <string.h>

Session *session_new(uint32_t id, PxDocument *doc, const char *path, const char *name, const char *label) {
    Session *s = px_calloc(1, sizeof *s);
    s->id = id;
    s->doc = doc;
    px_history_init(&s->history, doc, label, PX_HISTORY_DEFAULT_LIMIT);
    px_strlcpy(s->path, path ? path : "", sizeof s->path);
    px_strlcpy(s->name, name ? name : "", sizeof s->name);
    s->saved_serial = px_history_serial(&s->history);
    s->view.zoom = 1.0f;
    s->fit_pending = true;
    s->version = 1;
    s->dirty_all = true;
    return s;
}

void session_free(Session *s) {
    if (!s) return;
    px_history_free(&s->history);
    px_doc_free(s->doc);
    free(s);
}

bool session_is_modified(const Session *s) { return s->saved_serial != px_history_serial(&s->history); }

void session_mark_saved(Session *s, const char *path) {
    if (path) px_strlcpy(s->path, path, sizeof s->path);
    s->saved_serial = px_history_serial(&s->history);
}

void session_invalidate(Session *s, PxRect area) {
    s->version++;
    if (px_rect_is_empty(area)) return;
    if (px_doc_has_structure(s->doc)) {
        /* grupos, ajustes e estilos: a mudança alcança até o halo da composição (o mesmo
         * que a composição por região lê); ajuste não local: o documento inteiro */
        int halo = px_composite_halo(s->doc);
        if (halo < 0) {
            s->dirty_all = true;
            return;
        }
        halo = px_mini(halo, PX_MAX_DIM);
        area = px_rect(area.x - halo, area.y - halo, area.w + 2 * halo, area.h + 2 * halo);
    }
    s->dirty = px_rect_union(s->dirty, area);
}

void session_invalidate_all(Session *s) {
    s->version++;
    s->dirty_all = true;
}

bool session_take_dirty(Session *s, PxRect *area, bool *all) {
    bool changed = s->dirty_all || !px_rect_is_empty(s->dirty);
    *area = s->dirty;
    *all = s->dirty_all;
    s->dirty = px_rect(0, 0, 0, 0);
    s->dirty_all = false;
    return changed;
}

void session_commit(Session *s, const char *label) {
    px_history_push(&s->history, s->doc, label);
    session_invalidate_all(s);
}

void session_commit_area(Session *s, const char *label, PxRect area) {
    px_history_push(&s->history, s->doc, label);
    session_invalidate(s, area);
}

static bool restore(Session *s, const PxDocument *state) {
    if (!state) return false;
    int w = s->doc->width, h = s->doc->height;
    uint32_t active = s->doc->layers[s->doc->active].id;
    px_doc_free(s->doc);
    s->doc = px_doc_snapshot(state);
    /* Escolha de várias camadas fica fora do histórico: se o estado devolvido tiver outra
     * ativa, a anterior continua escolhida para o conjunto não encolher. */
    if (s->picked_count && s->picked_count < SESSION_PICK_MAX &&
        s->doc->layers[s->doc->active].id != active && px_doc_find_layer(s->doc, active) >= 0) {
        bool known = false;
        for (int i = 0; i < s->picked_count && !known; ++i) known = s->picked[i] == active;
        if (!known) s->picked[s->picked_count++] = active;
    }
    if (s->doc->width != w || s->doc->height != h) s->fit_pending = true;
    session_invalidate_all(s);
    return true;
}

bool session_undo(Session *s) { return restore(s, px_history_undo(&s->history)); }
bool session_redo(Session *s) { return restore(s, px_history_redo(&s->history)); }
bool session_goto(Session *s, int index) { return restore(s, px_history_goto(&s->history, index)); }

int session_history_source(const Session *s) {
    for (int i = 0; i < s->history.count; ++i)
        if (s->history.entries[i].serial == s->history_source) return i;
    return 0;
}
