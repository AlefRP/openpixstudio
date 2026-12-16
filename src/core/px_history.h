/*
 * px_history.h — desfazer/refazer por estados (especificacao/07-historico.md).
 *
 * Cada estado guarda uma cópia rasa do documento (px_doc_snapshot). Como os
 * rasters são compartilhados, só as camadas que mudaram ocupam memória nova.
 */
#ifndef PX_HISTORY_H
#define PX_HISTORY_H

#include "px_document.h"

#define PX_HISTORY_LABEL_MAX 64
#define PX_HISTORY_DEFAULT_LIMIT 50

/*
 * Imutabilidade: um estado guardado compartilha rasters e máscaras com o documento
 * atual, e quem altera pixels faz cópia na escrita (px_raster_make_unique). Em build
 * de depuração (sem NDEBUG) cada estado guarda sua impressão digital ao entrar e é
 * conferido ao ser restaurado: uma escrita sem cópia aborta ali, com o rótulo do
 * estado, em vez de corromper o desfazer em silêncio.
 */
#ifndef NDEBUG
#define PX_HISTORY_CHECKS 1
#else
#define PX_HISTORY_CHECKS 0
#endif

typedef struct PxHistoryEntry {
    char label[PX_HISTORY_LABEL_MAX];
    PxDocument *state;
    uint32_t serial;      /* identifica o estado mesmo depois que os mais antigos saem */
    uint64_t fingerprint; /* px_doc_fingerprint ao entrar; só com PX_HISTORY_CHECKS */
} PxHistoryEntry;

typedef struct PxHistory {
    PxHistoryEntry *entries;
    int count, cap;
    int current;
    int limit;
    uint32_t next_serial;
} PxHistory;

void px_history_init(PxHistory *h, const PxDocument *initial, const char *label, int limit);
void px_history_free(PxHistory *h);

/* Grava o documento como novo estado atual (descarta o que estava "à frente"). */
void px_history_push(PxHistory *h, const PxDocument *doc, const char *label);

/* Devolvem o estado a restaurar, ou NULL se não houver para onde ir. */
const PxDocument *px_history_undo(PxHistory *h);
const PxDocument *px_history_redo(PxHistory *h);
const PxDocument *px_history_goto(PxHistory *h, int index);

/* Índice do primeiro estado cuja impressão digital mudou desde que entrou, ou -1.
 * Sem PX_HISTORY_CHECKS não há o que comparar e devolve sempre -1. */
int px_history_first_changed(const PxHistory *h);

static inline bool px_history_can_undo(const PxHistory *h) { return h->current > 0; }
static inline bool px_history_can_redo(const PxHistory *h) { return h->current + 1 < h->count; }
static inline uint32_t px_history_serial(const PxHistory *h) { return h->entries[h->current].serial; }

#endif
