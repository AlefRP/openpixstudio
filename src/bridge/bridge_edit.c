/*
 * bridge_edit.c — ABI da "interação básica" (especificacao/16-interacao-basica.md):
 * área de transferência, comandos de seleção pelas cores, Preencher/Contornar,
 * alinhar camada, aparar e revelar tudo. Como no resto da ponte, só passam
 * números e ponteiros que pertencem ao motor; validação e histórico ficam nas
 * funções edit_* do editor.
 *
 * Códigos usados por ui/native.py (mudam junto com ele):
 *   qx_selection_command  op: 0 reselecionar, 1 aumentar, 2 semelhante
 *   qx_select_color_range kind: PxColorRangeKind (0 amostra, 1 realces, 2 meios-tons, 3 sombras)
 *   qx_stroke             position: PxStrokePosition (0 dentro, 1 centro, 2 fora)
 *   qx_layer_align        how: EdAlign (0 esquerda, 1 centro h., 2 direita, 3 topo, 4 centro v., 5 base)
 *   qx_trim               basis: PxTrimBasis; sides: bits ED_TRIM_* (1 topo, 2 base, 4 esquerda, 8 direita)
 */
#include "bridge_internal.h"
#include "editor/edit_arrange.h"
#include "editor/edit_fill.h"
#include "editor/edit_ops.h"
#include "editor/edit_selection.h"

#include <math.h>

static PxColor8 color_arg(int r, int g, int b) {
    return px_rgba((uint8_t)px_clampi(r, 0, 255), (uint8_t)px_clampi(g, 0, 255), (uint8_t)px_clampi(b, 0, 255), 255);
}

/* Operação disparada por menu: como os comandos, não roda com diálogo aberto nem no meio de um gesto. */
static bool busy(const Bridge *b) { return b->ed.modal || b->ed.dragging; }

/* ---------------------------------------------------------------------------
 * Seleção
 * ------------------------------------------------------------------------- */

QX_API(int, qx_selection_command, (Bridge *b, int op)) {
    if (busy(b)) return 0;
    switch (op) {
    case 0: return edit_selection_reselect(&b->ed);
    case 1: return edit_selection_grow_similar(&b->ed, true);
    case 2: return edit_selection_grow_similar(&b->ed, false);
    default: return 0;
    }
}

QX_API(int, qx_select_color_range, (Bridge *b, int kind, int r, int g, int blue, int fuzziness, int invert)) {
    if (b->ed.dragging || kind < 0 || kind >= PX_RANGE_COUNT) return 0;
    return edit_selection_color_range(&b->ed, (PxColorRangeKind)kind, color_arg(r, g, blue), fuzziness, invert != 0);
}

/*
 * Prévia do intervalo de cores: máscara de 8 bits do tamanho do documento
 * (*width × *height, sem espaço entre linhas). Vale até a próxima chamada desta
 * função ou até a ponte ser destruída. NULL sem documento.
 */
QX_API(const uint8_t *, qx_color_range_preview,
       (Bridge *b, int kind, int r, int g, int blue, int fuzziness, int invert, int *width, int *height)) {
    px_mask_release(b->range_preview);
    b->range_preview = NULL;
    if (!width || !height) return NULL;
    *width = *height = 0;
    if (kind < 0 || kind >= PX_RANGE_COUNT) return NULL;
    b->range_preview = edit_selection_color_range_mask(&b->ed, (PxColorRangeKind)kind, color_arg(r, g, blue),
                                                       fuzziness, invert != 0);
    if (!b->range_preview) return NULL;
    *width = b->range_preview->width;
    *height = b->range_preview->height;
    return b->range_preview->data;
}

/* ---------------------------------------------------------------------------
 * Preencher e contornar
 * ------------------------------------------------------------------------- */

static bool fill_options(PxFillOptions *o, int r, int g, int blue, float opacity, int mode, int preserve) {
    if (!isfinite(opacity) || mode < 0 || mode >= PX_BLEND_COUNT) return false;
    o->color = color_arg(r, g, blue);
    o->opacity = px_clamp01(opacity);
    o->mode = (PxBlendMode)mode;
    o->preserve_alpha = preserve != 0;
    o->ignore_selection = false;
    o->pattern = NULL;
    return true;
}

QX_API(int, qx_fill, (Bridge *b, int r, int g, int blue, float opacity, int mode, int preserve)) {
    PxFillOptions o;
    if (busy(b) || !fill_options(&o, r, g, blue, opacity, mode, preserve)) return 0;
    return edit_fill_options(&b->ed, &o);
}

/* Preencher com o padrão `index` da biblioteca (especificacao/19). */
QX_API(int, qx_fill_pattern, (Bridge *b, int index, float opacity, int mode, int preserve)) {
    PxFillOptions o;
    if (busy(b) || index < 0 || index >= b->ed.pattern_count || !fill_options(&o, 0, 0, 0, opacity, mode, preserve))
        return 0;
    o.pattern = b->ed.patterns[index];
    return edit_fill_options(&b->ed, &o);
}

QX_API(int, qx_stroke,
       (Bridge *b, int r, int g, int blue, float width, int position, float opacity, int mode, int preserve)) {
    PxFillOptions o;
    if (busy(b) || !fill_options(&o, r, g, blue, opacity, mode, preserve)) return 0;
    if (position < PX_STROKE_INSIDE || position > PX_STROKE_OUTSIDE) return 0;
    return edit_stroke_selection(&b->ed, &o, width, (PxStrokePosition)position);
}

/* ---------------------------------------------------------------------------
 * Camada e documento
 * ------------------------------------------------------------------------- */

QX_API(int, qx_layer_align, (Bridge *b, int how)) {
    if (busy(b) || how < 0 || how >= ED_ALIGN_COUNT) return 0;
    return edit_layer_align(&b->ed, (EdAlign)how);
}

QX_API(int, qx_trim, (Bridge *b, int basis, int sides)) {
    if (busy(b) || basis < 0 || basis >= PX_TRIM_COUNT) return 0;
    return edit_trim(&b->ed, (PxTrimBasis)basis, sides);
}

QX_API(int, qx_reveal_all, (Bridge *b)) { return !busy(b) && edit_reveal_all(&b->ed); }

/* ---------------------------------------------------------------------------
 * Área de transferência
 * ------------------------------------------------------------------------- */

QX_API(void, qx_copy_merged, (Bridge *b)) {
    if (!busy(b)) edit_copy_merged(&b->ed);
}

/* Imagem vinda de outro programa; o buffer é copiado (contrato de edit_insert.h). */
QX_API(int, qx_clipboard_set,
       (Bridge *b, const uint8_t *data, size_t length, size_t stride, int width, int height)) {
    return edit_clipboard_set(&b->ed, data, length, stride, width, height);
}

/*
 * Pixels RGBA do conteúdo atual (*width × *height, sem espaço entre linhas), ou
 * NULL se estiver vazia. Vale até a área de transferência mudar ("clipboard.serial"
 * no estado) ou a ponte ser destruída.
 */
QX_API(const uint8_t *, qx_clipboard, (Bridge *b, int *width, int *height)) {
    if (!width || !height) return NULL;
    const PxRaster *r = b->ed.clipboard;
    *width = r ? r->width : 0;
    *height = r ? r->height : 0;
    return r ? r->data : NULL;
}
