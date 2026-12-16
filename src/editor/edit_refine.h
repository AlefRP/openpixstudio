/*
 * edit_refine.h — refinar seleção (especificacao/24).
 *
 * O diálogo usa a prévia: a primeira chamada guarda a seleção de antes e cada
 * chamada mostra o refinamento dela (sem histórico); edit_refine_end grava UM
 * estado com a saída escolhida ou devolve a seleção de antes. A forma direta
 * (linha de comando) faz as duas coisas numa chamada.
 */
#ifndef PX_EDIT_REFINE_H
#define PX_EDIT_REFINE_H

#include "editor/editor.h"

typedef enum EditRefineOutput {
    EDIT_REFINE_SELECTION,  /* a seleção refinada */
    EDIT_REFINE_LAYER_MASK, /* máscara da camada ativa (substitui a que houver); sem seleção depois */
    EDIT_REFINE_NEW_LAYER,  /* cópia da camada ativa com a máscara; a original fica oculta */
    EDIT_REFINE_OUTPUT_COUNT
} EditRefineOutput;

typedef enum EditRefineView {
    EDIT_REFINE_VIEW_ANTS,    /* só o contorno */
    EDIT_REFINE_VIEW_OVERLAY, /* fora da seleção sob vermelho, como a máscara rápida */
    EDIT_REFINE_VIEW_BLACK,   /* a imagem × seleção sobre preto */
    EDIT_REFINE_VIEW_WHITE,   /* sobre branco */
    EDIT_REFINE_VIEW_COUNT
} EditRefineView;

/* `sample_all`: guia pela composição do documento; senão, pela camada ativa. */
bool edit_refine_preview(Editor *ed, const PxRefineOptions *o, bool sample_all, EditRefineView view);
bool edit_refine_end(Editor *ed, bool commit, EditRefineOutput output);
bool edit_selection_refine(Editor *ed, const PxRefineOptions *o, bool sample_all, EditRefineOutput output);

#endif
