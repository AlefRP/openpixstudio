/*
 * edit_selection.h — operações sobre a seleção do documento ativo: a FORMA
 * (difusão, expandir, contrair, borda, suavizar; especificacao/04-selecao.md) e
 * as seleções calculadas pelas cores (reselecionar, aumentar, semelhante e
 * intervalo de cores; especificacao/16-interacao-basica.md).
 *
 * Como em edit_ops.h, cada função valida o que precisa, executa e grava UM
 * estado no histórico. Devolvem false, com um aviso na barra de status e sem
 * alterar o documento, quando a operação não se aplica (sem documento, sem
 * seleção, gesto em andamento, resultado vazio).
 */
#ifndef PX_EDIT_SELECTION_H
#define PX_EDIT_SELECTION_H

#include "core/px_select.h"
#include "editor/editor.h"

#define EDIT_SELECTION_MAX_RADIUS 250.0f

/* Suaviza a borda da seleção; radius em pixels (0,1 a 250). */
bool edit_selection_feather(Editor *ed, float radius);
/* Aumenta a seleção em `pixels` para todos os lados. */
bool edit_selection_expand(Editor *ed, float pixels);
/* Diminui a seleção; se ela sumir, o documento fica sem seleção. */
bool edit_selection_contract(Editor *ed, float pixels);
/* Troca a seleção por uma faixa de largura `width` sobre a borda dela. */
bool edit_selection_border(Editor *ed, float width);
/* Arredonda cantos e some com pontas e furos menores que `radius` (px_mask_smooth). */
bool edit_selection_smooth(Editor *ed, float radius);

/* Há, no histórico, uma seleção anterior deste tamanho de documento para recuperar? */
bool edit_selection_can_reselect(const Editor *ed);
/* Traz de volta a seleção mais recente do histórico; só se aplica sem seleção ativa. */
bool edit_selection_reselect(Editor *ed);

/*
 * Estende a seleção às cores parecidas com as já selecionadas, usando a
 * tolerância e a opção "todas as camadas" da varinha mágica. `contiguous`:
 * só pixels ligados à seleção (Aumentar); sem ele, a imagem inteira (Semelhante).
 */
bool edit_selection_grow_similar(Editor *ed, bool contiguous);

/*
 * Intervalo de cores sobre a imagem composta. Havendo seleção, o resultado fica
 * restrito a ela (refino); sem seleção, vale o documento inteiro.
 */
bool edit_selection_color_range(Editor *ed, PxColorRangeKind kind, PxColor8 color, int fuzziness, bool invert);
/*
 * A máscara que edit_selection_color_range aplicaria, sem tocar no documento
 * (prévia do diálogo). O chamador libera com px_mask_release. NULL sem documento.
 */
PxMask *edit_selection_color_range_mask(const Editor *ed, PxColorRangeKind kind, PxColor8 color, int fuzziness,
                                        bool invert);

/*
 * Seleção a partir de uma máscara externa de 8 bits (0 = fora, 255 = dentro), do
 * tamanho do documento, combinada pela operação. `data` é emprestado só durante a
 * chamada; length precisa cobrir width × height. Um estado no histórico; máscara
 * vazia em REPLACE tira a seleção. Falha validada não muda o documento.
 */
bool edit_selection_from_mask(Editor *ed, const uint8_t *data, size_t length, int width, int height, PxSelOp op);

#endif
