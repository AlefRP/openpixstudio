/*
 * px_select.h — seleções calculadas a partir das cores da imagem
 * (especificacao/16-interacao-basica.md): Aumentar, Semelhante e Intervalo de cores.
 *
 * As funções só leem a imagem de amostra e devolvem uma máscara nova, do mesmo
 * tamanho dela; quem decide como combiná-la com a seleção do documento é o editor.
 */
#ifndef PX_SELECT_H
#define PX_SELECT_H

#include "px_mask.h"
#include "px_raster.h"

/*
 * Estende `selection` aos pixels cuja cor cabe na faixa das cores já selecionadas
 * (mínimo e máximo de cada canal RGBA entre os pixels ≥ 128), alargada em
 * `tolerance` níveis para cada lado. `contiguous` exige ligação por vizinhança de
 * 4 com a seleção atual (Aumentar); sem ele vale a imagem inteira (Semelhante).
 * NULL se os tamanhos diferirem ou se nenhum pixel estiver selecionado.
 */
PxMask *px_select_similar(const PxRaster *src, const PxMask *selection, int tolerance, bool contiguous);

typedef enum PxColorRangeKind {
    PX_RANGE_SAMPLED,    /* perto de uma cor de amostra */
    PX_RANGE_HIGHLIGHTS, /* luminosidade acima de 170 */
    PX_RANGE_MIDTONES,   /* luminosidade de 85 a 170 */
    PX_RANGE_SHADOWS,    /* luminosidade abaixo de 85 */
    PX_RANGE_COUNT
} PxColorRangeKind;

#define PX_RANGE_FUZZINESS_MAX 200

/*
 * Máscara suave do quanto cada pixel pertence ao intervalo. Na cor de amostra, o
 * peso cai em linha reta com a maior diferença entre os canais RGB e chega a zero
 * em `fuzziness` + 1 níveis; nos intervalos de tom, `fuzziness` é a largura da
 * transição na borda da faixa. O alfa do pixel multiplica o peso. `invert` devolve
 * o complemento.
 */
PxMask *px_select_color_range(const PxRaster *src, PxColorRangeKind kind, PxColor8 color, int fuzziness,
                              bool invert);

/*
 * Seleção rápida (especificacao/19): cresce a partir dos pixels marcados em `seeds`
 * (≥ 128; máscara do tamanho de src) pelos vizinhos de cor parecida com a média das
 * sementes, parando onde a cor salta de um pixel para o outro (bordas) e a até
 * `reach` px das sementes. NULL se os tamanhos diferirem ou não houver semente.
 */
PxMask *px_select_grow_seeds(const PxRaster *src, const PxMask *seeds, float reach);
/*
 * O mesmo, sem varrer nem devolver o documento inteiro: `bounds` contém todas as
 * sementes (pode ser maior que a caixa exata) e o resultado é uma máscara do tamanho
 * de *area (sementes + alcance, recortado a src), igual ao recorte de
 * px_select_grow_seeds nessa área; fora dela a seleção rápida não alcança.
 */
PxMask *px_select_grow_seeds_in(const PxRaster *src, const PxMask *seeds, PxRect bounds, float reach,
                                PxRect *area);

#endif
