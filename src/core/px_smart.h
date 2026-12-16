/*
 * px_smart.h — objeto inteligente (especificacao/32).
 *
 * Uma camada de pixels que guarda o conteúdo original e onde os quatro cantos dele estão.
 * Os pixels da camada são sempre gerados do original: escalar, girar, distorcer e espelhar
 * várias vezes não acumula perda, porque cada vez parte do original de novo.
 *
 * Imutável depois de pronto e com contagem de referências: os estados do histórico
 * compartilham o mesmo objeto. Os cantos ficam nas coordenadas do raster da camada (andam
 * com ela, como o caminho de uma camada de forma).
 */
#ifndef PX_SMART_H
#define PX_SMART_H

#include "px_raster.h"
#include "px_transform.h"

typedef struct PxSmart {
    int refs;
    PxRaster *original; /* conteúdo incorporado, retido */
    double quad[8];     /* cantos do original (sup. esq., sup. dir., inf. dir., inf. esq.) no raster da camada */
} PxSmart;

/* Retém `original`. Os cantos precisam ser finitos. NULL se algo for inválido. */
PxSmart *px_smart_new(PxRaster *original, const double quad[8]);
PxSmart *px_smart_retain(PxSmart *s);
void px_smart_release(PxSmart *s); /* aceita NULL */

/* Cópia com os cantos levados pela afim m: x' = m0·x + m2·y + m4, y' = m1·x + m3·y + m5. */
PxSmart *px_smart_transformed(const PxSmart *s, const double m[6]);
/* Cópia com os cantos trocados (mesmo original). */
PxSmart *px_smart_with_quad(const PxSmart *s, const double quad[8]);
/* Cópia com outro original no mesmo lugar (Substituir conteúdo). Retém `original`. */
PxSmart *px_smart_replaced(const PxSmart *s, PxRaster *original);

/*
 * Pixels gerados: o original levado aos cantos. *bounds recebe o retângulo inteiro que os
 * contém, nas coordenadas dos cantos; *out cobre *bounds. Erro: *out NULL.
 */
PxTransformResult px_smart_render(const PxSmart *s, PxTransformQuality quality, PxRaster **out, PxRect *bounds);

/* Cantos do retângulo w × h com o canto em (x, y), na ordem acima. */
void px_smart_rect_quad(double x, double y, double w, double h, double quad[8]);

#endif
