/*
 * tool.h — interface comum das ferramentas (padrão Strategy em C: tabela de funções).
 *
 * Cada ferramenta vive no seu próprio arquivo tool_*.c e exporta um ToolOps.
 * O editor encaminha os eventos do mouse para a ferramenta ativa:
 *
 *   press   → true se o gesto continua (aí recebe drag/release), false se terminou no clique
 *   drag    → mouse movido com o botão pressionado
 *   release → botão solto: a ferramenta grava o resultado no histórico
 *   cancel  → gesto interrompido (fechar documento, encerrar o programa)
 *   overlay → formas de prévia a desenhar por cima do documento
 *
 * Ferramentas de vários cliques (laço poligonal) guardam o que está em
 * construção entre um gesto e outro e usam dois ganchos opcionais:
 *
 *   key        → tecla com a ferramenta ativa, antes dos comandos; true se ela a usou
 *   deactivate → a ferramenta deixou de ser a ativa, o documento mudou ou o
 *                histórico andou: abandona o que estiver em construção
 *   hover      → o ponteiro andou sem botão pressionado (o laço magnético
 *                segue a borda entre os cliques)
 *
 * Cada ferramenta tem um bloco de estado próprio (state_size bytes, zerado),
 * criado pelo editor; nada de variáveis globais.
 */
#ifndef PX_TOOL_H
#define PX_TOOL_H

#include <stdbool.h>
#include <stddef.h>

#include "editor/ed_input.h"
#include "editor/overlay.h"

typedef struct Editor Editor;

typedef enum ToolId {
    TOOL_MOVE,
    TOOL_MARQUEE_RECT,
    TOOL_MARQUEE_ELLIPSE,
    TOOL_LASSO,
    TOOL_MAGIC_WAND,
    TOOL_CROP,
    TOOL_EYEDROPPER,
    TOOL_BRUSH,
    TOOL_PENCIL,
    TOOL_ERASER,
    TOOL_BUCKET,
    TOOL_GRADIENT,
    TOOL_HAND,
    TOOL_ZOOM,
    TOOL_CLONE,
    TOOL_POLYGON_LASSO,
    TOOL_SHAPE_RECT,    /* grupo Forma (U) */
    TOOL_SHAPE_ELLIPSE,
    TOOL_SHAPE_LINE,
    TOOL_PEN,
    TOOL_SPOT_HEAL, /* grupo Recuperação (J), especificacao/18 */
    TOOL_HEAL,
    TOOL_PATCH,
    TOOL_DODGE, /* grupo Exposição (O) */
    TOOL_BURN,
    TOOL_SPONGE,
    TOOL_BLUR, /* grupo Desfoque (R) */
    TOOL_SHARPEN,
    TOOL_SMUDGE,
    TOOL_HISTORY_BRUSH,  /* Y, especificacao/19 */
    TOOL_BG_ERASER,      /* grupo Borracha (E) */
    TOOL_MAGIC_ERASER,
    TOOL_COLOR_REPLACE,  /* grupo Pincel (B) */
    TOOL_RED_EYE,        /* grupo Recuperação (J) */
    TOOL_MAGNETIC_LASSO, /* grupo Laço (L) */
    TOOL_QUICK_SELECT,   /* grupo Varinha (W) */
    TOOL_PATTERN_STAMP,  /* grupo Carimbo (S) */
    TOOL_SHAPE_POLYGON,  /* grupo Forma (U), especificacao/26 */
    TOOL_DIRECT_SELECT,  /* A, especificacao/26 */
    TOOL_COUNT
} ToolId;

typedef struct ToolOps {
    size_t state_size;
    bool (*press)(Editor *ed, void *state, const PointerEvent *e);
    void (*drag)(Editor *ed, void *state, const PointerEvent *e);
    void (*release)(Editor *ed, void *state, const PointerEvent *e);
    void (*cancel)(Editor *ed, void *state);
    void (*overlay)(const Editor *ed, const void *state, bool dragging, OverlayList *out);
    void (*destroy)(void *state); /* libera o que o estado alocou (pode ser NULL) */
    bool (*key)(Editor *ed, void *state, int key, int mods); /* pode ser NULL */
    void (*deactivate)(Editor *ed, void *state);              /* pode ser NULL */
    /* ponteiro movido sem botão, com a ferramenta ativa (laço magnético); pode ser NULL */
    void (*hover)(Editor *ed, void *state, const PointerEvent *e);
} ToolOps;

typedef struct ToolInfo {
    const char *name;
    const char *hint; /* dica curta para a barra de opções */
    char key;         /* atalho (letra maiúscula); repetir alterna dentro do grupo */
    const ToolOps *ops;
} ToolInfo;

const ToolInfo *tool_info(ToolId id);
/* Ferramenta da tecla; se a atual é do mesmo grupo, a próxima do grupo. -1 se nenhuma. */
int tool_for_key(char key, ToolId current);

#endif
