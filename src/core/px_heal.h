/*
 * px_heal.h — recuperação (especificacao/18): troca uma área por uma amostra cujos
 * tons se ajustam às bordas. A correção é a solução harmônica da equação de Poisson
 * (Pérez, Gangnet e Blake, "Poisson Image Editing", 2003): f = amostra + d, com
 * Δd = 0 dentro da área e d = original − amostra na borda.
 *
 * Sem histórico nem interface. Coordenadas de `weight` e `box` são as da camada.
 */
#ifndef PX_HEAL_H
#define PX_HEAL_H

#include "px_paint.h"

/* Maior área (em pixels da caixa) que a recuperação aceita. */
#define PX_HEAL_MAX_PIXELS (2048 * 2048)

/* Peso por pixel da camada: data[(y − rect.y)·rect.w + (x − rect.x)] para (x, y) em rect. */
typedef struct PxWeightMap {
    const float *data;
    PxRect rect;
} PxWeightMap;

/*
 * Recompõe dst (mesmo tamanho de base) onde o peso é > 0, dentro de box:
 * resultado = base + (f − base)·peso. Com has_source, a amostra de p é
 * base(p + (dx, dy)); sem origem, f é o preenchimento suave a partir das bordas.
 * Pixels cuja amostra cai fora de base voltam ao valor de base.
 * Devolve true se algum pixel ficou diferente de base. Recusa (false, dst intacto)
 * caixas maiores que PX_HEAL_MAX_PIXELS ou tamanhos que não batem.
 */
bool px_heal_region(PxRaster *dst, const PxRaster *base, PxWeightMap weight, PxRect box, bool has_source, int dx,
                    int dy);

/*
 * Correspondência por proximidade: procura em volta da área (weight > 0 em box) o
 * deslocamento cuja vizinhança mais se parece com a borda da área. false se
 * nenhuma posição candidata couber na camada.
 */
bool px_heal_find_source(const PxRaster *base, PxWeightMap weight, PxRect box, int *dx, int *dy);

/*
 * Recupera a área pintada pelo traço (cobertura × seleção), antes de px_stroke_end:
 * em PX_PAINT_CLONE com a origem do clone; nos outros modos com a origem achada
 * por px_heal_find_source (ou, sem nenhuma, com o preenchimento suave).
 * Atualiza changed e a área suja do traço.
 */
bool px_stroke_heal(PxStroke *s, PxDocument *d);

/*
 * Correção: na camada ativa, a área selecionada recebe a amostra deslocada de
 * (dx, dy), ajustada às bordas. Sem seleção, camada bloqueada, deslocamento
 * fora da faixa ou sem mudança, devolve false e deixa o documento como estava.
 * `changed` (pode ser NULL) recebe a área alterada, em coordenadas do documento.
 */
bool px_patch_selection(PxDocument *d, int dx, int dy, PxRect *changed);

#endif
