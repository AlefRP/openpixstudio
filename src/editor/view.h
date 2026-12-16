/*
 * view.h — zoom e posição da vista de um documento (matemática pura).
 *
 * Coordenadas de "tela" são relativas ao canto da área do documento.
 * tela = pan + imagem * zoom
 */
#ifndef PX_VIEW_H
#define PX_VIEW_H

#include <stdbool.h>

#define VIEW_ZOOM_MIN 0.01f
#define VIEW_ZOOM_MAX 32.0f

typedef struct View {
    float zoom;         /* 1 = 100 % */
    float pan_x, pan_y; /* posição do canto (0, 0) da imagem na área */
} View;

static inline void view_to_image(const View *v, float sx, float sy, float *x, float *y) {
    *x = (sx - v->pan_x) / v->zoom;
    *y = (sy - v->pan_y) / v->zoom;
}

static inline void view_to_screen(const View *v, float x, float y, float *sx, float *sy) {
    *sx = v->pan_x + x * v->zoom;
    *sy = v->pan_y + y * v->zoom;
}

/* Muda o zoom mantendo fixo o ponto da imagem que está sob (ax, ay). */
void view_set_zoom(View *v, float zoom, float ax, float ay);
/* Próximo nível da escala de zoom (direction > 0 aproxima, < 0 afasta). */
void view_zoom_step(View *v, int direction, float ax, float ay);
/* Ajusta a imagem à área, centralizada, com margem; limit_100 impede ampliar além de 100 %. */
void view_fit(View *v, float area_w, float area_h, int image_w, int image_h, float margin, bool limit_100);

#endif
