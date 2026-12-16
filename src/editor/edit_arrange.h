/*
 * edit_arrange.h — posição da camada e limites do documento: alinhar a camada
 * ativa, aparar a imagem e revelar o que está fora da tela
 * (especificacao/16-interacao-basica.md).
 *
 * Nenhuma delas reamostra pixels. Cada chamada grava UM estado no histórico;
 * quando não há nada a mudar (camada já alinhada, nada a aparar), devolvem
 * false com o motivo na barra de status e o documento fica como estava.
 */
#ifndef PX_EDIT_ARRANGE_H
#define PX_EDIT_ARRANGE_H

#include "editor/editor.h"

typedef enum EdAlign {
    ED_ALIGN_LEFT,
    ED_ALIGN_HCENTER,
    ED_ALIGN_RIGHT,
    ED_ALIGN_TOP,
    ED_ALIGN_VCENTER,
    ED_ALIGN_BOTTOM,
    ED_ALIGN_COUNT
} EdAlign;

/* Lados que edit_trim pode cortar (combináveis com |). */
enum {
    ED_TRIM_TOP = 1 << 0,
    ED_TRIM_BOTTOM = 1 << 1,
    ED_TRIM_LEFT = 1 << 2,
    ED_TRIM_RIGHT = 1 << 3,
    ED_TRIM_ALL = ED_TRIM_TOP | ED_TRIM_BOTTOM | ED_TRIM_LEFT | ED_TRIM_RIGHT
};

/*
 * Move a camada ativa para que os pixels dela (alfa > 0) encostem no lado ou no
 * centro pedido da seleção; sem seleção, da tela. Vale o bloqueio da camada.
 */
bool edit_layer_align(Editor *ed, EdAlign how);

/* Corta as margens que são só sobra (ver PxTrimBasis), nos lados pedidos. */
bool edit_trim(Editor *ed, PxTrimBasis basis, int sides);

/* Aumenta a tela até caber tudo o que as camadas têm fora dela. */
bool edit_reveal_all(Editor *ed);

#endif
