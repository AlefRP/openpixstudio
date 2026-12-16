/*
 * overlay.h — o que desenhar por cima do documento (prévias das ferramentas).
 *
 * As ferramentas só DESCREVEM as formas, em coordenadas da imagem; quem desenha
 * é a camada gráfica. Assim o editor não depende de OpenGL.
 */
#ifndef PX_OVERLAY_H
#define PX_OVERLAY_H

typedef enum OverlayKind {
    OVERLAY_RECT,    /* retângulo tracejado (x0, y0)-(x1, y1) */
    OVERLAY_ELLIPSE, /* elipse inscrita no retângulo */
    OVERLAY_PATH,    /* linha aberta por `points` (count pontos) */
    OVERLAY_LINE,    /* segmento com marcadores nas pontas */
    OVERLAY_CROP,    /* retângulo de corte; escurece o resto da imagem */
    OVERLAY_BRUSH,   /* círculo do pincel: centro (x0, y0), raio x1 */
    OVERLAY_SEGMENTS, /* segmentos soltos: `points` em pares (x0, y0, x1, y1), count pontos */
    OVERLAY_POINTS    /* marcadores do tamanho da tela em `points`; x0 = OverlayMark */
} OverlayKind;

typedef enum OverlayMark {
    OVERLAY_MARK_SQUARE, /* âncora */
    OVERLAY_MARK_FILLED, /* âncora escolhida */
    OVERLAY_MARK_ROUND   /* ponta de alça */
} OverlayMark;

typedef struct Overlay {
    OverlayKind kind;
    float x0, y0, x1, y1;
    const float *points;
    int count;
} Overlay;

#define OVERLAY_MAX 8

typedef struct OverlayList {
    Overlay items[OVERLAY_MAX];
    int count;
} OverlayList;

static inline void overlay_push(OverlayList *l, Overlay o) {
    if (l->count < OVERLAY_MAX) l->items[l->count++] = o;
}

#endif
