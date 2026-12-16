/*
 * edit_liquify.h — Liquefazer (especificacao/25).
 *
 * A janela do Liquefazer trabalha sobre uma cópia: begin recorta a camada ativa
 * em camada ∪ tela, os traços deformam só o campo e a prévia, e end grava UM
 * estado (“Liquefazer”) com a imagem deformada — misturada pela seleção, como os
 * filtros — ou descarta tudo. Coordenadas dos traços: as da prévia (o canto dela
 * fica em edit_liquify_area().x/y do documento).
 */
#ifndef PX_EDIT_LIQUIFY_H
#define PX_EDIT_LIQUIFY_H

#include "editor/editor.h"

bool edit_liquify_begin(Editor *ed);
/* Um segmento do arrasto; *dirty (opcional) recebe a área da prévia que mudou. */
bool edit_liquify_stroke(Editor *ed, PxLiquifyTool tool, const PxLiquifyBrush *brush, float x0, float y0, float x1,
                         float y1, PxRect *dirty);
/* Volta o campo inteiro ao nulo. */
bool edit_liquify_reset(Editor *ed);
/* Imagem deformada atual (NULL fora do Liquefazer) e o espaço dela no documento. */
const PxRaster *edit_liquify_preview(const Editor *ed);
PxRect edit_liquify_area(const Editor *ed);
bool edit_liquify_end(Editor *ed, bool commit);

#endif
