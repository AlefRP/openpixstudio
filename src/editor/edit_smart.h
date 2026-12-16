/*
 * edit_smart.h — objetos inteligentes (especificacao/32).
 *
 * Converter guarda os pixels da camada como conteúdo original; a partir daí escalar,
 * girar, distorcer e espelhar geram os pixels de novo do original (edit_transform.c),
 * e pintura e efeitos são recusados até rasterizar (Camada → Rasterizar). Cada operação
 * confirmada é UM estado no histórico; falhas avisam o hospedeiro e não mudam nada.
 */
#ifndef PX_EDIT_SMART_H
#define PX_EDIT_SMART_H

#include "editor/editor.h"

/* A camada de pixels ativa vira objeto inteligente (o original é o retângulo com conteúdo). */
bool edit_layer_to_smart(Editor *ed);
/*
 * Troca o conteúdo do objeto inteligente ativo por `content` (retido): ele ocupa o
 * mesmo lugar com a mesma escala, rotação e perspectiva, centrado onde estava o
 * anterior. Se isso não couber na perspectiva atual, ocupa os mesmos cantos.
 */
bool edit_smart_replace(Editor *ed, PxRaster *content, const char *label);
/* Conteúdo original do objeto inteligente ativo (nova referência), ou NULL. */
PxRaster *edit_smart_content(Editor *ed);

#endif
