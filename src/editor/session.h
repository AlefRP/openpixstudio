/*
 * session.h — um documento aberto: o documento, seu histórico, arquivo, vista e
 * a região que precisa ser redesenhada.
 */
#ifndef PX_SESSION_H
#define PX_SESSION_H

#include "core/px_history.h"
#include "editor/view.h"

#define SESSION_PATH_MAX 1024
#define SESSION_NAME_MAX 128
#define SESSION_PICK_MAX 256 /* camadas escolhidas além da ativa */

/* Onde as ferramentas de pintura escrevem (especificacao/17). */
typedef enum SessionPaintTarget {
    SESSION_TARGET_PIXELS, /* pixels da camada ativa */
    SESSION_TARGET_MASK    /* máscara da camada ativa, quando ela tiver uma */
} SessionPaintTarget;

typedef struct Session {
    uint32_t id; /* único durante a execução (caches da interface usam como chave) */
    PxDocument *doc;
    PxHistory history;
    char path[SESSION_PATH_MAX]; /* projeto .apx; vazio = ainda não salvo como projeto */
    char name[SESSION_NAME_MAX];
    uint32_t saved_serial; /* estado do histórico na última gravação */
    View view;
    bool fit_pending; /* ajustar a vista à área assim que ela for conhecida */
    uint32_t version; /* muda a cada alteração visível */
    PxRect dirty;     /* região alterada desde o último redesenho */
    bool dirty_all;
    bool quick_mask;                 /* máscara rápida: o pincel pinta a seleção */
    SessionPaintTarget paint_target; /* alvo do pincel; não entra no histórico */
    uint32_t history_source;         /* serial do estado de origem do pincel do histórico; 0 = o primeiro */
    uint32_t selection_preview;      /* muda quando a seleção muda durante um gesto, antes do histórico */
    /* Camadas escolhidas além da ativa (ids; especificacao/21). Não entram no histórico. */
    uint32_t picked[SESSION_PICK_MAX];
    int picked_count;
} Session;

/* Assume a posse de doc. label = rótulo do primeiro estado ("Novo", "Abrir"...). */
Session *session_new(uint32_t id, PxDocument *doc, const char *path, const char *name, const char *label);
void session_free(Session *s);

bool session_is_modified(const Session *s);
void session_mark_saved(Session *s, const char *path);

/* Marca região para redesenho sem gravar no histórico (prévias, gestos). */
void session_invalidate(Session *s, PxRect area);
void session_invalidate_all(Session *s);
/* Lê e zera a região pendente. Devolve false se nada mudou. */
bool session_take_dirty(Session *s, PxRect *area, bool *all);

/* Grava o documento atual como um estado do histórico. */
void session_commit(Session *s, const char *label);
void session_commit_area(Session *s, const char *label, PxRect area);

/* Desfazer/refazer: substituem o documento pelo estado escolhido. */
bool session_undo(Session *s);
bool session_redo(Session *s);
bool session_goto(Session *s, int index);

/* Índice do estado de origem do pincel do histórico (o primeiro, se o escolhido já saiu). */
int session_history_source(const Session *s);

#endif
