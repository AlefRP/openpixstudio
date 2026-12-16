/*
 * bridge_layers.c — ABI das operações de seleção, máscara de camada, camadas
 * geradas (texto) e histograma. Como no resto da ponte, a interface só recebe
 * inteiros, números e ponteiros que pertencem ao motor; a validação e o
 * histórico ficam nas funções edit_* do editor.
 *
 * Códigos usados por ui/native.py (mudam junto com ele):
 *   qx_selection_modify  op: 0 difusão, 1 expandir, 2 contrair, 3 borda, 4 suavizar
 *   qx_layer_mask        op: 0 adicionar (value = PxMaskInit), 1 excluir, 2 aplicar,
 *                            3 inverter, 4 ativar/desativar (value), 5 preencher
 *                            (value 0..255), 6 carregar como seleção
 */
#include "bridge_internal.h"
#include "core/px_composite.h"
#include "core/px_histogram.h"
#include "editor/edit_generated.h"
#include "editor/edit_layer_mask.h"
#include "editor/edit_ops.h"
#include "editor/edit_selection.h"
#include "editor/edit_structure.h"
#include "editor/preview.h"

#include <math.h>
#include <string.h>

QX_EXPORT int qx_selection_modify(Bridge *b, int op, float amount);
QX_EXPORT int qx_layer_mask(Bridge *b, int op, int value);
QX_EXPORT int qx_layer_merge_visible(Bridge *b);
QX_EXPORT int qx_layer_rasterize(Bridge *b);
QX_EXPORT const unsigned char *qx_mask_thumb(Bridge *b, int index);
QX_EXPORT const char *qx_layer_source(Bridge *b, int index);
QX_EXPORT int qx_text_layer_put(Bridge *b, int index, const uint8_t *rgba, int width, int height, int x, int y,
                                    const char *name, const char *source_json);
QX_EXPORT int qx_histogram(Bridge *b, int source, uint32_t *out_bins, uint32_t *out_peak);

int qx_selection_modify(Bridge *b, int op, float amount) {
    switch (op) {
    case 0: return edit_selection_feather(&b->ed, amount);
    case 1: return edit_selection_expand(&b->ed, amount);
    case 2: return edit_selection_contract(&b->ed, amount);
    case 3: return edit_selection_border(&b->ed, amount);
    case 4: return edit_selection_smooth(&b->ed, amount);
    default: return 0;
    }
}

int qx_layer_mask(Bridge *b, int op, int value) {
    switch (op) {
    case 0: return value >= PX_MASK_REVEAL_ALL && value <= PX_MASK_FROM_SELECTION &&
                   edit_layer_mask_add(&b->ed, (PxMaskInit)value);
    case 1: return edit_layer_mask_remove(&b->ed);
    case 2: return edit_layer_mask_apply(&b->ed);
    case 3: return edit_layer_mask_invert(&b->ed);
    case 4: return edit_layer_mask_set_enabled(&b->ed, value != 0);
    case 5: return edit_layer_mask_fill(&b->ed, (uint8_t)px_clampi(value, 0, 255));
    case 6: return edit_layer_mask_to_selection(&b->ed);
    default: return 0;
    }
}

int qx_layer_merge_visible(Bridge *b) { return edit_layer_merge_visible(&b->ed); }

int qx_layer_rasterize(Bridge *b) { return edit_layer_rasterize(&b->ed); }

/* Miniatura 48 × 48 da máscara, em tons de cinza. O buffer é o mesmo de qx_thumb: copie antes da próxima chamada. */
const unsigned char *qx_mask_thumb(Bridge *b, int index) {
    Session *s = editor_session(&b->ed);
    if (!s || index < 0 || index >= s->doc->layer_count || !s->doc->layers[index].mask) return NULL;
    const PxMask *m = s->doc->layers[index].mask;
    const int size = QX_THUMB_SIZE;
    memset(b->thumb, 0, sizeof b->thumb);
    float k = (float)size / (float)px_maxi(m->width, m->height);
    int w = px_maxi(1, (int)((float)m->width * k)), h = px_maxi(1, (int)((float)m->height * k));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t v = px_mask_get(m, x * m->width / w, y * m->height / h);
            unsigned char *o = b->thumb + (((y + (size - h) / 2) * size) + x + (size - w) / 2) * 4;
            o[0] = o[1] = o[2] = v;
            o[3] = 255;
        }
    }
    return b->thumb;
}

/* Dados de origem da camada gerada (JSON da interface) ou NULL. Vale até a próxima alteração do documento. */
const char *qx_layer_source(Bridge *b, int index) {
    Session *s = editor_session(&b->ed);
    if (!s || index < 0 || index >= s->doc->layer_count || !s->doc->layers[index].source) return NULL;
    return s->doc->layers[index].source->text;
}

int qx_text_layer_put(Bridge *b, int index, const uint8_t *rgba, int width, int height, int x, int y,
                      const char *name, const char *source_json) {
    return edit_generated_layer_put(&b->ed, index, rgba, width, height, x, y, name, source_json);
}

/*
 * Histograma: out_bins recebe 4 × 256 contagens (luminosidade, R, G, B).
 * source: 0 = imagem composta, 1 = camada ativa. Devolve 0 se não houver documento.
 */
int qx_histogram(Bridge *b, int source, uint32_t *out_bins, uint32_t *out_peak) {
    Session *s = editor_session(&b->ed);
    if (!s || !out_bins) return 0;
    PxHistogram h;
    if (source == 1 && px_doc_active_layer(s->doc)->kind == PX_LAYER_RASTER) {
        px_histogram_compute(px_doc_active_layer(s->doc)->pixels, &h);
    } else {
        PxRaster *composite = px_composite(s->doc);
        px_histogram_compute(composite, &h);
        px_raster_release(composite);
    }
    memcpy(out_bins, h.bins, sizeof h.bins);
    if (out_peak) *out_peak = h.peak;
    return 1;
}

/* Grupos (op e alvo conferidos por edit_group) e camadas de ajuste. */
QX_API(int, qx_group, (Bridge *b, int op, int target)) { return edit_group(&b->ed, op, target); }

QX_API(int, qx_adjustment_begin, (Bridge *b, int kind, int editing)) {
    return preview_adjustment_begin(&b->ed, (PxEffectKind)kind, editing != 0);
}

/* Composição sem a camada `index`, para editar o texto dela na tela sem vê-lo duas vezes. Usa a
 * vaga da prévia de transformação (as duas não convivem); vale até a próxima prévia; index < 0 solta. */
QX_API(const uint8_t *, qx_composite_without, (Bridge *b, int index)) {
    px_raster_release(b->transform_preview);
    b->transform_preview = NULL;
    Session *s = editor_session(&b->ed);
    if (!s || index < 0 || index >= s->doc->layer_count) return NULL;
    PxDocument *copy = px_doc_snapshot(s->doc);
    copy->layers[index].visible = false;
    b->transform_preview = px_composite(copy);
    px_doc_free(copy);
    return b->transform_preview ? b->transform_preview->data : NULL;
}

/* ---- Consulta de cores (especificacao/29) ---- */

/* Carrega um .cube como a tabela da consulta; devolve o lado da tabela 3D, ou o número de
 * entradas com sinal negativo se for 1D (0 em erro, com mensagem). */
QX_API(int, qx_lut_load, (Bridge *b, const char *path)) {
    if (!path || !editor_lut_load(&b->ed, path))
        return 0;
    return b->ed.lut->is_3d ? b->ed.lut->size : -b->ed.lut->size;
}

/* Solta a tabela carregada (e a prévia). */
QX_API(void, qx_lut_clear, (Bridge *b)) {
    editor_lut_clear(&b->ed);
    px_raster_release(b->transform_preview);
    b->transform_preview = NULL;
}

/* Composição com a tabela aplicada à camada ativa (cópia; o documento não muda), na vaga da
 * prévia de transformação; NULL sem tabela, sem documento ou se a camada não aceitar pixels. */
QX_API(const uint8_t *, qx_lut_preview, (Bridge *b, float amount)) {
    px_raster_release(b->transform_preview);
    b->transform_preview = NULL;
    Session *s = editor_session(&b->ed);
    if (!s || !b->ed.lut || !isfinite(amount)) return NULL;
    PxDocument *copy = px_doc_snapshot(s->doc);
    PxRaster *original = px_raster_retain(px_doc_active_layer(copy)->pixels);
    if (px_lut_apply_layer(copy, copy->active, original, b->ed.lut, amount)) b->transform_preview = px_composite(copy);
    px_raster_release(original);
    px_doc_free(copy);
    return b->transform_preview ? b->transform_preview->data : NULL;
}

/* Aplica a tabela à camada ativa com a intensidade 0..1: um estado no histórico. */
QX_API(int, qx_lut_apply, (Bridge *b, float amount)) {
    px_raster_release(b->transform_preview);
    b->transform_preview = NULL;
    return edit_color_lookup(&b->ed, amount);
}
