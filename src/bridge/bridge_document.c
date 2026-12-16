/*
 * bridge_document.c — ABI da leva 2 (especificacao/17-camadas-e-documento.md):
 * máscara de recorte, camadas de preenchimento, guias, canais alfa, máscara
 * rápida, alvo do pincel e transformação por quatro cantos. Como no resto da
 * ponte, só passam números e ponteiros; validação e histórico ficam no editor.
 *
 * Códigos usados por ui/native.py (mudam junto com ele):
 *   qx_guide     op: 0 nova, 1 mover (index), 2 excluir (index), 3 limpar todas
 *   qx_channel   op: 0 salvar seleção (index -1 = canal novo; mode = PxSelOp), 1 carregar
 *                (mode = PxSelOp, invert), 2 excluir, 3 renomear (name)
 *   qx_fill_layer / qx_fill_default: QX_FILL_VALUES floats na ordem
 *                kind, gradient, reverse, color[4], color2[4], angle, scale, padrão
 *                (índice da biblioteca; -1 = manter o da camada), número de paradas
 *                (0 ou 2..16) e 16 paradas de 5 floats (posição, RGBA 0..1)
 */
#include "bridge_internal.h"
#include "editor/edit_compose.h"
#include "editor/edit_document.h"
#include "editor/edit_selection.h"
#include "editor/edit_smart.h"
#include "editor/edit_transform.h"

#include <math.h>
#include <string.h>

#define QX_FILL_STOP_FIRST 15 /* especificacao/19: padrão e paradas depois dos 13 valores da leva 2 */
#define QX_FILL_VALUES (QX_FILL_STOP_FIRST + PX_GRADIENT_MAX_STOPS * 5)

static bool busy(const Bridge *b) { return b->ed.modal || b->ed.dragging; }

/* ---------------------------------------------------------------------------
 * Recorte e preenchimento
 * ------------------------------------------------------------------------- */

QX_API(int, qx_layer_clip, (Bridge *b, int index, int clipped)) {
    return !busy(b) && edit_layer_set_clipped(&b->ed, index, clipped != 0);
}

/* Lê a especificação dos floats; false se algum número for inválido (o editor confere as faixas). */
static bool spec_from(const float *v, PxFillSpec *s) {
    for (int i = 0; i < QX_FILL_VALUES; ++i)
        if (!isfinite(v[i])) return false;
    if (v[0] < 0 || v[0] >= PX_FILL_KIND_COUNT || v[1] < 0 || v[1] >= PX_GRADIENT_COUNT) return false;
    s->kind = (PxFillKind)(int)v[0];
    s->gradient = (PxGradientKind)(int)v[1];
    s->reverse = v[2] != 0.0f;
    for (int i = 0; i < 4; ++i) {
        s->color[i] = v[3 + i];
        s->color2[i] = v[7 + i];
    }
    s->angle = v[11];
    s->scale = v[12];
    /* v[13]: padrão da biblioteca (-1 = manter o da camada); v[14]: paradas (0 = só as duas cores) */
    s->pattern = NULL;
    memset(&s->stops, 0, sizeof s->stops);
    int count = (int)v[14];
    if (count < 0 || count == 1 || count > PX_GRADIENT_MAX_STOPS) return false;
    s->stops.count = count;
    for (int i = 0; i < count; ++i) {
        const float *stop = v + QX_FILL_STOP_FIRST + i * 5;
        s->stops.stops[i].position = stop[0];
        for (int c = 0; c < 4; ++c) s->stops.stops[i].color[c] = stop[1 + c];
    }
    return true;
}

/* index < 0: nova camada acima da ativa; senão, troca a especificação dessa camada. */
QX_API(int, qx_fill_layer, (Bridge *b, int index, const float *values)) {
    PxFillSpec spec;
    if (busy(b) || !values || !spec_from(values, &spec)) return 0;
    if (spec.kind == PX_FILL_PATTERN) { /* o padrão é emprestado: a camada retém a própria cópia */
        int pattern = (int)values[13];
        const Session *s = editor_session(&b->ed);
        if (pattern >= 0 && pattern < b->ed.pattern_count) spec.pattern = b->ed.patterns[pattern];
        else if (pattern < 0 && s && index >= 0 && index < s->doc->layer_count && s->doc->layers[index].fill)
            spec.pattern = s->doc->layers[index].fill->pattern;
    }
    return index < 0 ? edit_fill_layer_add(&b->ed, &spec) : edit_fill_layer_set(&b->ed, index, &spec);
}

/* Especificação inicial para o diálogo, a partir das cores da frente e do fundo. */
QX_API(void, qx_fill_default, (Bridge *b, int kind, float *out)) {
    if (!out) return;
    PxFillSpec s;
    px_fill_spec_default(&s, (PxFillKind)px_clampi(kind, 0, PX_FILL_KIND_COUNT - 1), b->ed.ts.fg, b->ed.ts.bg);
    const float values[QX_FILL_STOP_FIRST] = {(float)s.kind, (float)s.gradient, s.reverse ? 1.0f : 0.0f,
                                              s.color[0], s.color[1], s.color[2], s.color[3],
                                              s.color2[0], s.color2[1], s.color2[2], s.color2[3], s.angle, s.scale,
                                              b->ed.pattern_count ? (float)px_clampi(b->ed.ts.pattern, 0, b->ed.pattern_count - 1)
                                                                  : -1.0f,
                                              0.0f};
    for (int i = 0; i < QX_FILL_VALUES; ++i) out[i] = i < QX_FILL_STOP_FIRST ? values[i] : 0.0f;
}

/* ---------------------------------------------------------------------------
 * Guias e canais
 * ------------------------------------------------------------------------- */

QX_API(int, qx_guide, (Bridge *b, int op, int index, int vertical, float position)) {
    if (busy(b)) return 0;
    switch (op) {
    case 0: return edit_guide_add(&b->ed, vertical != 0, position);
    case 1: return edit_guide_move(&b->ed, index, position);
    case 2: return edit_guide_remove(&b->ed, index);
    case 3: return edit_guides_clear(&b->ed);
    default: return 0;
    }
}

QX_API(int, qx_channel, (Bridge *b, int op, int index, int mode, int invert, const char *name)) {
    if (busy(b) || mode < PX_SEL_REPLACE || mode > PX_SEL_INTERSECT) return 0;
    switch (op) {
    case 0: return edit_channel_save(&b->ed, index, (PxSelOp)mode, name);
    case 1: return edit_channel_load(&b->ed, index, (PxSelOp)mode, invert != 0);
    case 2: return edit_channel_delete(&b->ed, index);
    case 3: return name && edit_channel_rename(&b->ed, index, name);
    default: return 0;
    }
}

/* ---------------------------------------------------------------------------
 * Máscara rápida e alvo do pincel
 * ------------------------------------------------------------------------- */

QX_API(int, qx_quick_mask, (Bridge *b, int on)) { return !busy(b) && edit_quick_mask(&b->ed, on != 0); }

QX_API(int, qx_paint_target, (Bridge *b, int target)) {
    if (busy(b) || target < SESSION_TARGET_PIXELS || target > SESSION_TARGET_MASK) return 0;
    return edit_paint_target(&b->ed, (SessionPaintTarget)target);
}

/* ---------------------------------------------------------------------------
 * Quatro cantos: 8 doubles (x, y) na ordem superior esquerdo, superior direito,
 * inferior direito, inferior esquerdo, em coordenadas do documento.
 * ------------------------------------------------------------------------- */

QX_API(int, qx_transform_quad, (Bridge *b, const double *quad)) {
    return !busy(b) && edit_layer_transform_quad(&b->ed, quad);
}

/* Composição com a camada transformada; vale até a próxima prévia de transformação. */
QX_API(const uint8_t *, qx_transform_quad_preview, (Bridge *b, const double *quad)) {
    px_raster_release(b->transform_preview);
    b->transform_preview = NULL;
    if (!quad || !edit_layer_transform_quad_preview_frame(&b->ed, quad, &b->layer_frame)) {
        edit_preview_frame_release(&b->layer_frame);
        return NULL;
    }
    return b->layer_frame.frame->data;
}

QX_API(int, qx_selection_transform, (Bridge *b, const double *quad)) {
    return !busy(b) && edit_selection_transform_quad(&b->ed, quad);
}

/* ---------------------------------------------------------------------------
 * Automação e IA (especificacao/20): colocar arquivo e seleção como máscara
 * ------------------------------------------------------------------------- */

QX_API(int, qx_place, (Bridge *b, const char *path, int x, int y, int center)) {
    return path && !busy(b) && editor_place_path(&b->ed, path, x, y, center != 0);
}

/* Objeto inteligente (especificacao/32): converter a camada ativa, trocar o conteúdo pela
 * imagem de um arquivo e gravar o conteúdo original. 1 se deu certo; erro: mensagem. */
QX_API(int, qx_layer_to_smart, (Bridge *b)) { return !busy(b) && edit_layer_to_smart(&b->ed); }

QX_API(int, qx_smart_replace, (Bridge *b, const char *path)) {
    return path && !busy(b) && editor_smart_replace_path(&b->ed, path);
}

QX_API(int, qx_smart_export, (Bridge *b, const char *path)) {
    return path && !busy(b) && editor_smart_export_path(&b->ed, path);
}

/* Máscara da seleção (width × height bytes, 0..255) do documento ativo; NULL sem seleção.
 * Vale até a próxima mudança no documento: copie na hora. */
QX_API(const uint8_t *, qx_selection_mask, (Bridge *b, int *width, int *height)) {
    const Session *s = editor_session(&b->ed);
    if (!s || !s->doc->selection || !width || !height) return NULL;
    *width = s->doc->selection->width;
    *height = s->doc->selection->height;
    return s->doc->selection->data;
}

QX_API(int, qx_selection_set, (Bridge *b, const uint8_t *data, size_t length, int width, int height, int op)) {
    if (busy(b) || op < PX_SEL_REPLACE || op > PX_SEL_INTERSECT) return 0;
    return edit_selection_from_mask(&b->ed, data, length, width, height, (PxSelOp)op);
}
