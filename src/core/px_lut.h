/*
 * px_lut.h — tabela de consulta de cores (LUT) 1D ou 3D, como no formato .cube
 * ("Cube LUT Specification", Adobe, versão 1.0 [P]). Consulta de cores (especificacao/29).
 *
 * As entradas são RGB float; numa LUT 3D o vermelho varia mais rápido, depois o verde,
 * depois o azul. A consulta é trilinear (3D) ou linear por canal (1D), com a entrada
 * levada do domínio [min, max] de cada canal para o índice. Imutável depois de pronta e
 * com contagem de referências.
 */
#ifndef PX_LUT_H
#define PX_LUT_H

#include "px_document.h"

#define PX_LUT_3D_MAX 128    /* 128³ entradas ≈ 25 MB; os .cube comuns têm 17, 33 ou 65 */
#define PX_LUT_1D_MAX 65536
#define PX_LUT_TITLE_MAX 128

typedef struct PxLut {
    int refs;
    bool is_3d;
    int size; /* lado (3D: size³ entradas; 1D: size entradas) */
    float domain_min[3], domain_max[3];
    float *rgb; /* entradas × 3 */
    char title[PX_LUT_TITLE_MAX];
} PxLut;

/* Lê o texto de um .cube; NULL com a linha e o motivo em err. */
PxLut *px_lut_parse(const char *text, size_t length, char *err, size_t err_size);
/* LUT 3D identidade de lado `size` (2..PX_LUT_3D_MAX), para testes. */
PxLut *px_lut_identity(int size);
PxLut *px_lut_retain(PxLut *lut);
void px_lut_release(PxLut *lut); /* aceita NULL */

/* Consulta um RGB 0..1 (fora do domínio é limitado à borda). */
void px_lut_sample(const PxLut *lut, const float in[3], float out[3]);

/*
 * Aplica a LUT aos pixels `original` e troca os da camada pelo resultado, como
 * px_effect_apply: só camadas que aceitam pixels e não estão bloqueadas; com seleção,
 * resultado = original + (LUT − original) · seleção. amount 0..1 mistura com o original;
 * o alfa não muda.
 */
bool px_lut_apply_layer(PxDocument *d, int layer_index, const PxRaster *original, const PxLut *lut, float amount);

#endif
