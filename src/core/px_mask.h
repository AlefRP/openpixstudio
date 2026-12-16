/*
 * px_mask.h — máscara de 8 bits (0 = fora, 255 = dentro) com contagem de referências.
 * Usada para a seleção do documento (ver especificacao/04-selecao.md).
 */
#ifndef PX_MASK_H
#define PX_MASK_H

#include "px_base.h"

typedef struct PxMask {
    int width, height;
    int refcount;
    uint8_t *data;
    /*
     * Cache do menor retângulo que contém todos os bytes != 0 (w == 0 = vazia).
     * px_mask_bounds e px_mask_is_empty usam e guardam o resultado; quem escreve
     * em data por fora de px_mask.c/px_mask_ops.c deve chamar px_mask_invalidate
     * (ou px_mask_set_bounds, se os limites já forem conhecidos).
     */
    int bounds_x, bounds_y, bounds_w, bounds_h;
    bool bounds_valid;
} PxMask;

typedef enum PxSelOp {
    PX_SEL_REPLACE,
    PX_SEL_ADD,
    PX_SEL_SUBTRACT,
    PX_SEL_INTERSECT
} PxSelOp;

PxMask *px_mask_new(int width, int height);      /* tudo 0 */
PxMask *px_mask_new_full(int width, int height); /* tudo 255 */
PxMask *px_mask_new_filled(int width, int height, uint8_t value);
PxMask *px_mask_clone(const PxMask *src);
PxMask *px_mask_retain(PxMask *m);
void px_mask_release(PxMask *m); /* aceita NULL */
void px_mask_make_unique(PxMask **m);
/* Invalida o cache de limites: chamar depois de escrever em data diretamente. */
void px_mask_invalidate(PxMask *m);
/* Registra limites exatos já calculados (w == 0 ou h == 0 = vazia). */
void px_mask_set_bounds(PxMask *m, PxRect bounds);

/* Valor no ponto; fora da máscara vale 0. */
static inline uint8_t px_mask_get(const PxMask *m, int x, int y) {
    if (x < 0 || y < 0 || x >= m->width || y >= m->height) return 0;
    return m->data[(size_t)y * (size_t)m->width + (size_t)x];
}

/* Formas (desenham 255 por cima do que existe, com borda suavizada quando indicado). */
void px_mask_fill_rect(PxMask *m, PxRect r);
void px_mask_fill_ellipse(PxMask *m, PxRect bounds);
/* Polígono fechado, regra par-ímpar; xy = x0, y0, x1, y1, ... (n pontos). */
void px_mask_fill_polygon(PxMask *m, const float *xy, int n);

/* dst ← combinação(dst, src) — ambas do mesmo tamanho. */
void px_mask_combine(PxMask *dst, const PxMask *src, PxSelOp op);
void px_mask_invert(PxMask *m);
bool px_mask_is_empty(const PxMask *m);
/* Menor retângulo com valores > 0; false se vazia. */
bool px_mask_bounds(const PxMask *m, PxRect *out);

/*
 * Contorno da máscara: fronteira entre pixels "dentro" (≥ 128) e "fora", como
 * segmentos horizontais/verticais x0, y0, x1, y1 nas bordas dos pixels.
 * Devolve o número de segmentos; *segments (4 floats cada) deve ser liberado com free().
 */
int px_mask_outline(const PxMask *m, float **segments);

PxMask *px_mask_crop(const PxMask *m, PxRect area);
/* Como px_mask_crop, mas o que cair fora da máscara recebe `outside` em vez de 0. */
PxMask *px_mask_crop_fill(const PxMask *m, PxRect area, uint8_t outside);
PxMask *px_mask_flipped(const PxMask *m, bool horizontal);
PxMask *px_mask_rotated(const PxMask *m, int quarter_turns_cw);
/* Nova máscara no tamanho pedido, com interpolação bilinear. */
PxMask *px_mask_resampled(const PxMask *m, int width, int height);

/* ---- operações de seleção (px_mask_ops.c) ---- */

/* Linha grossa de pontas retas entre dois pontos, com borda suavizada. */
void px_mask_fill_line(PxMask *m, float x0, float y0, float x1, float y1, float width);
/* Difusão: suaviza a borda com um desfoque gaussiano de desvio `radius` pixels. */
void px_mask_feather(PxMask *m, float radius);
/*
 * Expande (pixels > 0) ou contrai (pixels < 0) a região marcada, com cantos
 * arredondados. A máscara é tratada como dentro/fora (corte em 128); a nova
 * borda sai suavizada em um pixel.
 */
void px_mask_grow(PxMask *m, float pixels);
/* Faixa de largura `width` centrada na borda da máscara (nova máscara). */
PxMask *px_mask_border(const PxMask *m, float width);
/*
 * Suaviza o contorno: cada pixel passa a valer a maioria da vizinhança quadrada
 * de lado 2·radius + 1 (corte em 128). Arestas retas ficam como estão; cantos,
 * pontas e furos menores que o raio são arredondados ou somem.
 */
void px_mask_smooth(PxMask *m, float radius);

typedef enum PxStrokePosition {
    PX_STROKE_INSIDE,
    PX_STROKE_CENTER,
    PX_STROKE_OUTSIDE
} PxStrokePosition;

/*
 * Faixa de `width` pixels para traçar o contorno da máscara: por dentro, centrada
 * ou por fora dela (nova máscara). A borda do documento conta como limite: uma
 * seleção que encosta nela recebe o traço por dentro também ali.
 */
PxMask *px_mask_stroke(const PxMask *m, float width, PxStrokePosition position);

#endif
