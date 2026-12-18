/* edit_multi.c — várias camadas de uma vez (edit_multi.h, especificacao/21). */
#include "editor/edit_multi.h"

#include <stdlib.h>
#include <string.h>

static Session *ready(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active) {
        editor_status(ed, "Conclua a operação atual antes de continuar.");
        return NULL;
    }
    return s;
}

static int picked_slot(const Session *s, uint32_t id) {
    for (int i = 0; i < s->picked_count; ++i)
        if (s->picked[i] == id) return i;
    return -1;
}

static void unpick_slot(Session *s, int slot) {
    s->picked[slot] = s->picked[--s->picked_count];
}

static void pick_id(Session *s, uint32_t id) {
    if (picked_slot(s, id) < 0 && s->picked_count < SESSION_PICK_MAX) s->picked[s->picked_count++] = id;
}

/* Tira da escolha ids que não existem mais (desfazer, excluir) e a própria ativa. */
static void prune(Session *s) {
    const PxDocument *d = s->doc;
    for (int i = s->picked_count - 1; i >= 0; --i) {
        int index = px_doc_find_layer(d, s->picked[i]);
        if (index < 0 || index == d->active) unpick_slot(s, i);
    }
}

bool edit_layer_is_picked(const Session *s, int index) {
    if (!s || index < 0 || index >= s->doc->layer_count) return false;
    return index == s->doc->active || picked_slot(s, s->doc->layers[index].id) >= 0;
}

static int compare_int(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

int edit_picked(const Session *s, int *out, int max) {
    if (!s || !out || max < 1) return 0;
    const PxDocument *d = s->doc;
    int n = 0;
    out[n++] = d->active;
    for (int i = 0; i < s->picked_count && n < max; ++i) {
        int index = px_doc_find_layer(d, s->picked[i]);
        if (index >= 0 && index != d->active) out[n++] = index;
    }
    qsort(out, (size_t)n, sizeof *out, compare_int);
    return n;
}

bool edit_layer_pick(Editor *ed, int index, EdPick how) {
    Session *s = editor_session(ed);
    if (!s || index < 0 || index >= s->doc->layer_count || (unsigned)how >= ED_PICK_COUNT) return false;
    PxDocument *d = s->doc;
    prune(s);
    uint32_t id = d->layers[index].id;
    switch (how) {
    case ED_PICK_ONLY:
        s->picked_count = 0;
        d->active = index;
        break;
    case ED_PICK_TOGGLE:
        if (index == d->active) { /* tirar a ativa: outra escolhida assume */
            if (!s->picked_count) return false;
            int next = px_doc_find_layer(d, s->picked[s->picked_count - 1]);
            unpick_slot(s, s->picked_count - 1);
            if (next < 0) return false;
            d->active = next;
        } else if (picked_slot(s, id) >= 0) {
            unpick_slot(s, picked_slot(s, id));
        } else { /* entra e vira a ativa; a anterior continua escolhida */
            pick_id(s, d->layers[d->active].id);
            d->active = index;
        }
        break;
    default: { /* faixa: da ativa até a clicada, a ativa não muda */
        int lo = index < d->active ? index : d->active, hi = index < d->active ? d->active : index;
        s->picked_count = 0;
        for (int i = lo; i <= hi; ++i)
            if (i != d->active) pick_id(s, d->layers[i].id);
        break;
    }
    }
    prune(s);
    return true;
}

/* ---------------------------------------------------------------------------
 * Vínculo
 * ------------------------------------------------------------------------- */

static bool all_movable(Editor *ed, const PxDocument *d, const int *picked, int n) {
    for (int i = 0; i < n; ++i)
        if (px_doc_layer_locked(d, picked[i])) {
            editor_status(ed, "A camada \"%s\" está bloqueada.", d->layers[picked[i]].name);
            return false;
        }
    return true;
}

bool edit_layers_link(Editor *ed, bool link) {
    Session *s = ready(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    int picked[SESSION_PICK_MAX + 1];
    int n = edit_picked(s, picked, SESSION_PICK_MAX + 1);
    if (link) {
        if (n < 2) {
            editor_status(ed, "Escolha duas camadas ou mais (Ctrl+clique no painel Camadas) para vincular.");
            return false;
        }
        uint32_t shared = d->layers[picked[0]].link, next = 0;
        bool same = shared != 0;
        for (int i = 1; i < n; ++i) same = same && d->layers[picked[i]].link == shared;
        if (same) {
            editor_status(ed, "Essas camadas já estão vinculadas.");
            return false;
        }
        for (int i = 0; i < d->layer_count; ++i)
            if (d->layers[i].link > next) next = d->layers[i].link;
        editor_flush_pending(ed);
        for (int i = 0; i < n; ++i) d->layers[picked[i]].link = next + 1;
    } else {
        bool any = false;
        for (int i = 0; i < n; ++i) any = any || d->layers[picked[i]].link;
        if (!any) {
            editor_status(ed, "Nenhuma das camadas escolhidas está vinculada.");
            return false;
        }
        editor_flush_pending(ed);
        for (int i = 0; i < n; ++i) d->layers[picked[i]].link = 0;
    }
    /* vínculo de uma camada só não significa nada */
    for (int i = 0; i < d->layer_count; ++i) {
        uint32_t id = d->layers[i].link;
        if (!id) continue;
        int members = 0;
        for (int j = 0; j < d->layer_count; ++j) members += d->layers[j].link == id;
        if (members < 2) d->layers[i].link = 0;
    }
    session_commit(s, link ? "Vincular camadas" : "Desvincular camadas");
    return true;
}

int edit_move_set(const Session *s, int *out, int max) {
    if (!s || !out || max < 1) return 0;
    const PxDocument *d = s->doc;
    int picked[SESSION_PICK_MAX + 1];
    int n = edit_picked(s, picked, SESSION_PICK_MAX + 1), count = 0;
    if (d->layers[d->active].kind == PX_LAYER_RASTER && !px_doc_layer_locked(d, d->active))
        out[count++] = d->active; /* a ativa primeiro (encaixe) */
    for (int i = 0; i < d->layer_count && count < max; ++i) {
        if (i == d->active || d->layers[i].kind != PX_LAYER_RASTER || px_doc_layer_locked(d, i)) continue;
        bool include = false;
        for (int k = 0; k < n && !include; ++k)
            include = picked[k] == i || (d->layers[i].link && d->layers[i].link == d->layers[picked[k]].link);
        if (include) out[count++] = i;
    }
    return count;
}

bool edit_layers_nudge(Editor *ed, int dx, int dy) {
    Session *s = ready(ed);
    if (!s || !editor_require_movable(ed)) return false;
    PxDocument *d = s->doc;
    int set[SESSION_PICK_MAX + 1];
    int n = edit_move_set(s, set, SESSION_PICK_MAX + 1);
    int x[SESSION_PICK_MAX + 1], y[SESSION_PICK_MAX + 1];
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        const PxLayer *l = &d->layers[set[i]];
        x[i] = px_layer_offset_clamp((int64_t)l->x + dx, l->pixels->width);
        y[i] = px_layer_offset_clamp((int64_t)l->y + dy, l->pixels->height);
        changed = changed || x[i] != l->x || y[i] != l->y;
    }
    if (!changed) return false; /* já no limite: nada entra no histórico */
    editor_flush_pending(ed);
    for (int i = 0; i < n; ++i) {
        d->layers[set[i]].x = x[i];
        d->layers[set[i]].y = y[i];
    }
    session_commit(s, "Mover");
    return true;
}

/* ---------------------------------------------------------------------------
 * Alinhar e distribuir
 * ------------------------------------------------------------------------- */

typedef struct Item {
    int index;
    int64_t left, top, w, h; /* pixels (alfa > 0) em coordenadas do documento */
    int64_t key;             /* posição usada para ordenar e distribuir (dobrada nos centros) */
} Item;

static int collect(Editor *ed, Session *s, Item *items, int min_count, const char *verb) {
    PxDocument *d = s->doc;
    int picked[SESSION_PICK_MAX + 1];
    int n = edit_picked(s, picked, SESSION_PICK_MAX + 1), count = 0;
    if (!all_movable(ed, d, picked, n)) return -1;
    for (int i = 0; i < n; ++i) {
        const PxLayer *l = &d->layers[picked[i]];
        PxRect content;
        if (l->kind == PX_LAYER_GROUP || !px_raster_content_bounds(l->pixels, &content)) continue;
        items[count++] = (Item){picked[i], (int64_t)l->x + content.x, (int64_t)l->y + content.y, content.w, content.h,
                                0};
    }
    if (count < min_count) {
        editor_status(ed, "Escolha %d camadas com pixels ou mais para %s.", min_count, verb);
        return -1;
    }
    return count;
}

static int64_t anchor(const Item *it, EdAlign how) {
    switch (how) {
    case ED_ALIGN_LEFT: return 2 * it->left;
    case ED_ALIGN_HCENTER: return 2 * it->left + it->w;
    case ED_ALIGN_RIGHT: return 2 * (it->left + it->w);
    case ED_ALIGN_TOP: return 2 * it->top;
    case ED_ALIGN_VCENTER: return 2 * it->top + it->h;
    default: return 2 * (it->top + it->h);
    }
}

static bool vertical(EdAlign how) { return how >= ED_ALIGN_TOP; }

/* Deslocamento para o ponto de ancoragem (em coordenadas dobradas) chegar a `target`. */
static int64_t shift_to(const Item *it, EdAlign how, int64_t target) {
    int64_t t = target - anchor(it, how) + 1; /* metade arredondada para cima: floor((delta + 1) / 2) */
    return t >= 0 ? t / 2 : -((-t + 1) / 2);
}

static bool move_items(PxDocument *d, const Item *items, const int64_t *shift, int count, EdAlign how) {
    bool changed = false;
    for (int i = 0; i < count; ++i) {
        PxLayer *l = &d->layers[items[i].index];
        if (vertical(how)) {
            int y = px_layer_offset_clamp(l->y + shift[i], l->pixels->height);
            changed = changed || y != l->y;
            l->y = y;
        } else {
            int x = px_layer_offset_clamp(l->x + shift[i], l->pixels->width);
            changed = changed || x != l->x;
            l->x = x;
        }
    }
    return changed;
}

bool edit_layers_align(Editor *ed, EdAlign how) {
    Session *s = ready(ed);
    if (!s || (unsigned)how >= ED_ALIGN_COUNT) return false;
    Item items[SESSION_PICK_MAX + 1];
    int count = collect(ed, s, items, 2, "alinhar");
    if (count < 0) return false;
    int64_t lo = INT64_MAX, hi = INT64_MIN;
    for (int i = 0; i < count; ++i) {
        int64_t a = vertical(how) ? items[i].top : items[i].left;
        int64_t b = a + (vertical(how) ? items[i].h : items[i].w);
        lo = a < lo ? a : lo;
        hi = b > hi ? b : hi;
    }
    int64_t shift[SESSION_PICK_MAX + 1];
    for (int i = 0; i < count; ++i) {
        int64_t size = vertical(how) ? items[i].h : items[i].w, target;
        if (how == ED_ALIGN_LEFT || how == ED_ALIGN_TOP) target = 2 * lo;
        else if (how == ED_ALIGN_RIGHT || how == ED_ALIGN_BOTTOM) target = 2 * hi;
        else target = 2 * (lo + (hi - lo - size) / 2) + size; /* centro, como edit_layer_align */
        shift[i] = shift_to(&items[i], how, target);
    }
    PxDocument *d = s->doc;
    bool any = false;
    for (int i = 0; i < count; ++i) any = any || shift[i];
    if (!any) {
        editor_status(ed, "As camadas já estão alinhadas.");
        return false;
    }
    editor_flush_pending(ed);
    if (!move_items(d, items, shift, count, how)) {
        editor_status(ed, "As camadas já estão no limite da área de trabalho.");
        return false;
    }
    session_commit(s, "Alinhar camadas");
    return true;
}

static int by_key(const void *a, const void *b) {
    const Item *x = a, *y = b;
    if (x->key != y->key) return (x->key > y->key) - (x->key < y->key);
    return (x->index > y->index) - (x->index < y->index);
}

bool edit_layers_distribute(Editor *ed, EdAlign how) {
    Session *s = ready(ed);
    if (!s || (unsigned)how >= ED_ALIGN_COUNT) return false;
    Item items[SESSION_PICK_MAX + 1];
    int count = collect(ed, s, items, 3, "distribuir");
    if (count < 0) return false;
    for (int i = 0; i < count; ++i) items[i].key = anchor(&items[i], how);
    qsort(items, (size_t)count, sizeof *items, by_key);
    int64_t first = items[0].key, last = items[count - 1].key;
    int64_t shift[SESSION_PICK_MAX + 1] = {0};
    bool any = false;
    for (int i = 1; i < count - 1; ++i) {
        /* alvo em coordenadas dobradas, arredondado para um pixel inteiro do ponto de ancoragem */
        int64_t span = last - first;
        int64_t target = first + (span * i + (count - 1) / 2) / (count - 1);
        shift[i] = shift_to(&items[i], how, target);
        any = any || shift[i];
    }
    if (!any) {
        editor_status(ed, "As camadas já estão distribuídas.");
        return false;
    }
    editor_flush_pending(ed);
    if (!move_items(s->doc, items, shift, count, how)) {
        editor_status(ed, "As camadas já estão no limite da área de trabalho.");
        return false;
    }
    session_commit(s, "Distribuir camadas");
    return true;
}

/* ---------------------------------------------------------------------------
 * Excluir
 * ------------------------------------------------------------------------- */

bool edit_layers_delete(Editor *ed) {
    Session *s = ready(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    int picked[SESSION_PICK_MAX + 1];
    int n = edit_picked(s, picked, SESSION_PICK_MAX + 1);
    uint32_t ids[SESSION_PICK_MAX + 1];
    int count = 0, skipped = 0;
    for (int i = 0; i < n; ++i) {
        if (px_doc_layer_locked(d, picked[i])) skipped++;
        else ids[count++] = d->layers[picked[i]].id;
    }
    if (!count) {
        editor_status(ed, "As camadas escolhidas estão bloqueadas.");
        return false;
    }
    editor_flush_pending(ed);
    int deleted = 0;
    for (int i = count - 1; i >= 0; --i) { /* de cima para baixo: grupos levam o conteúdo junto */
        int index = px_doc_find_layer(d, ids[i]);
        if (index >= 0 && px_doc_delete_layer(d, index)) deleted++;
    }
    s->picked_count = 0;
    if (!deleted) {
        editor_status(ed, "O documento precisa de pelo menos uma camada.");
        return false;
    }
    session_commit(s, deleted > 1 ? "Excluir camadas" : "Excluir camada");
    /* Uma frase por número: o sufixo "s" não serve de plural em outro idioma. */
    if (skipped)
        editor_status(ed,
                      skipped == 1 ? "%d camada bloqueada ficou no documento."
                                   : "%d camadas bloqueadas ficaram no documento.",
                      skipped);
    return true;
}
