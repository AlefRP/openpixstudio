/* Layer-wide transforms: validates state and commits one undoable operation.
 * The selection and canvas dimensions are preserved; pixels outside the canvas
 * remain in the layer. Translation is relative to the existing layer position.
 */
#ifndef PX_EDIT_TRANSFORM_H
#define PX_EDIT_TRANSFORM_H

#include "editor/editor.h"
#include "editor/edit_limits.h"
#include "core/px_transform.h"

/* True also for identity (which creates no history entry); errors ask the host
 * to display an explanation and leave pixels, position and history unchanged. */
bool edit_layer_transform(Editor *ed, const PxTransform *transform, int dx, int dy);

/* Independent composition; caller releases it. No document/history mutation.
 * NULL on invalid geometry, state or allocation failure; no host dialog. */
PxRaster *edit_layer_transform_preview(Editor *ed, const PxTransform *transform, int dx, int dy);

/*
 * Moldura da prévia reaproveitada entre quadros: a composição do documento com a camada
 * ativa no lugar novo. O primeiro quadro (ou depois de o documento mudar) compõe tudo;
 * os seguintes refazem só a união de onde a moldura diferia do documento com onde passa
 * a diferir (retângulo da camada ∪ destino, mais o halo da composição).
 */
typedef struct EditPreviewFrame {
    PxRaster *frame;          /* tamanho do documento; dono único */
    uint32_t session, version;
    int layer;
    PxRect differs;           /* onde a moldura difere da composição do documento */
    PxRect changed;           /* refeito no último quadro (o documento inteiro no primeiro) */
} EditPreviewFrame;
void edit_preview_frame_release(EditPreviewFrame *f);
/* false (e a moldura solta) em geometria ou estado inválidos, sem mensagem. */
bool edit_layer_transform_preview_frame(Editor *ed, const PxTransform *transform, int dx, int dy,
                                        EditPreviewFrame *f);
bool edit_layer_transform_quad_preview_frame(Editor *ed, const double quad[8], EditPreviewFrame *f);

/*
 * Transformação por quatro cantos (inclinar, distorcer, perspectiva —
 * especificacao/17). quad são os cantos de destino da camada ativa, em
 * coordenadas do documento: superior esquerdo, superior direito, inferior
 * direito, inferior esquerdo (x, y de cada um). A máscara acompanha. Mesmas
 * regras de edit_layer_transform: UM estado no histórico, falha sem mudança.
 */
bool edit_layer_transform_quad(Editor *ed, const double quad[8]);
/* Prévia da composição; NULL se o quadrilátero for inválido (sem mensagem). */
PxRaster *edit_layer_transform_quad_preview(Editor *ed, const double quad[8]);
/*
 * Transforma a seleção: os cantos do retângulo que a contém vão para quad
 * (coordenadas do documento). O que sair da tela é cortado.
 */
bool edit_selection_transform_quad(Editor *ed, const double quad[8]);

#endif
