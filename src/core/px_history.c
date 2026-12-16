#include "px_history.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void free_entry(PxHistoryEntry *e) {
    px_doc_free(e->state);
    e->state = NULL;
}

static void append(PxHistory *h, const PxDocument *doc, const char *label) {
    if (h->count == h->cap) {
        h->cap = h->cap ? h->cap * 2 : 16;
        h->entries = px_realloc(h->entries, (size_t)h->cap * sizeof(PxHistoryEntry));
    }
    PxHistoryEntry *e = &h->entries[h->count++];
    px_strlcpy(e->label, label ? label : "", sizeof e->label);
    e->state = px_doc_snapshot(doc);
    e->serial = h->next_serial++;
    e->fingerprint = PX_HISTORY_CHECKS ? px_doc_fingerprint(e->state) : 0;
    h->current = h->count - 1;
}

int px_history_first_changed(const PxHistory *h) {
    if (!PX_HISTORY_CHECKS) return -1;
    for (int i = 0; i < h->count; ++i)
        if (px_doc_fingerprint(h->entries[i].state) != h->entries[i].fingerprint) return i;
    return -1;
}

/* Estado prestes a voltar para o documento: em depuração, tem de estar intacto. */
static void check_intact(const PxHistoryEntry *e) {
    if (PX_HISTORY_CHECKS && px_doc_fingerprint(e->state) != e->fingerprint) {
        fprintf(stderr, "px_history: o estado \"%s\" (%u) mudou depois de gravado; "
                        "alguém escreveu num raster compartilhado sem cópia na escrita.\n",
                e->label, (unsigned)e->serial);
        abort();
    }
}

void px_history_init(PxHistory *h, const PxDocument *initial, const char *label, int limit) {
    memset(h, 0, sizeof *h);
    h->limit = limit > 1 ? limit : PX_HISTORY_DEFAULT_LIMIT;
    h->next_serial = 1;
    append(h, initial, label);
}

void px_history_free(PxHistory *h) {
    for (int i = 0; i < h->count; ++i) free_entry(&h->entries[i]);
    free(h->entries);
    memset(h, 0, sizeof *h);
}

void px_history_push(PxHistory *h, const PxDocument *doc, const char *label) {
    /* descarta os estados à frente do atual (o "refazer" deixa de existir) */
    for (int i = h->current + 1; i < h->count; ++i) free_entry(&h->entries[i]);
    h->count = h->current + 1;

    append(h, doc, label);

    /* respeita o limite descartando o mais antigo */
    while (h->count > h->limit) {
        free_entry(&h->entries[0]);
        memmove(&h->entries[0], &h->entries[1], (size_t)(h->count - 1) * sizeof(PxHistoryEntry));
        h->count--;
        h->current--;
    }
}

const PxDocument *px_history_goto(PxHistory *h, int index) {
    if (index < 0 || index >= h->count || index == h->current) return NULL;
    check_intact(&h->entries[index]);
    h->current = index;
    return h->entries[index].state;
}

const PxDocument *px_history_undo(PxHistory *h) { return px_history_goto(h, h->current - 1); }

const PxDocument *px_history_redo(PxHistory *h) { return px_history_goto(h, h->current + 1); }
