/*
 * px_liquify.h — Liquefazer (especificacao/25): um campo de deslocamento por pixel
 * que o pincel deforma; a imagem final amostra a original onde o campo aponta.
 *
 * Mapeamento para trás: saída(p) = original(p + D(p)), bilinear, com cor
 * premultiplicada pelo alfa na interpolação. Cada toque do pincel compõe o campo
 * com uma deformação local de peso w(p) = pressão × queda(distância/raio).
 */
#ifndef PX_LIQUIFY_H
#define PX_LIQUIFY_H

#include "px_base.h"
#include "px_raster.h"

typedef enum PxLiquifyTool {
    PX_LIQUIFY_PUSH,        /* empurrar na direção do arrasto */
    PX_LIQUIFY_RECONSTRUCT, /* volta ao original aos poucos */
    PX_LIQUIFY_TWIRL_CW,    /* girar no sentido horário */
    PX_LIQUIFY_TWIRL_CCW,   /* girar no sentido anti-horário */
    PX_LIQUIFY_PUCKER,      /* contrair em direção ao centro do pincel */
    PX_LIQUIFY_BLOAT,       /* inflar a partir do centro */
    PX_LIQUIFY_TOOL_COUNT
} PxLiquifyTool;

typedef struct PxLiquifyBrush {
    float size;     /* diâmetro, 2..1500 px */
    float pressure; /* 0..1 */
    float density;  /* 0..1: 0 = queda suave desde o centro, 1 = quase uniforme até a borda */
} PxLiquifyBrush;

#define PX_LIQUIFY_MAX_SIZE 1500.0f

typedef struct PxLiquify {
    int width, height;
    float *dx, *dy; /* deslocamento para trás, em px */
} PxLiquify;

PxLiquify *px_liquify_new(int width, int height); /* campo nulo */
void px_liquify_free(PxLiquify *f);
bool px_liquify_brush_valid(const PxLiquifyBrush *b);
/* Campo todo nulo? */
bool px_liquify_is_identity(const PxLiquify *f);
void px_liquify_reset(PxLiquify *f);

/*
 * Um toque em (x, y), no espaço do campo. Empurrar usa o deslocamento do arrasto
 * (mx, my) desde o toque anterior; as outras ignoram. *dirty recebe a área do campo
 * que mudou (vazia se nada mudou).
 */
void px_liquify_dab(PxLiquify *f, PxLiquifyTool tool, const PxLiquifyBrush *b, float x, float y, float mx, float my,
                    PxRect *dirty);

/*
 * Um segmento do arrasto, de (x0, y0) a (x1, y1): toques a cada ¼ do raio.
 * Devolve a área que mudou.
 */
PxRect px_liquify_stroke(PxLiquify *f, PxLiquifyTool tool, const PxLiquifyBrush *b, float x0, float y0, float x1,
                         float y1);

/* Desenha em `out` (mesmo tamanho) a área `area` de `src` deformada pelo campo. */
void px_liquify_render(const PxLiquify *f, const PxRaster *src, PxRaster *out, PxRect area);

#endif
