/*
 * Stable opaque C ABI for the Qt UI. Pixels, tools, history and effects stay native.
 *
 * Regras desta fronteira (as assinaturas mudam junto com ui/native.py):
 *   - a interface só recebe inteiros, números e ponteiros que pertencem ao motor;
 *   - toda entrada é conferida aqui ou na função edit_ do editor que ela chama:
 *     índices fora da faixa e números não finitos são ignorados, nunca guardados;
 *   - a ponte não decide nada do documento: validação e histórico ficam no editor.
 */
#include "bridge_internal.h"
#include "bridge/bridge_gpu.h"
#include "core/px_composite.h"
#include "editor/edit_multi.h"
#include "editor/commands.h"
#include "editor/edit_insert.h"
#include "editor/edit_ops.h"
#include "editor/edit_refine.h"
#include "editor/edit_transform.h"
#include "editor/editor_settings.h"
#include "editor/preview.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Códigos de qx_pointer e de qx_layer usados por ui/. */
enum { POINTER_PRESS, POINTER_DRAG, POINTER_RELEASE, POINTER_HOVER };
enum { LAYER_SELECT, LAYER_VISIBLE, LAYER_LOCKED, LAYER_OPACITY, LAYER_BLEND, LAYER_RENAME, LAYER_PICK_TOGGLE, LAYER_PICK_RANGE };

static void show_dialog(void *user, EdDialog dialog) { ((Bridge *)user)->dialog = dialog; }

static bool finite2(float a, float b) { return isfinite(a) && isfinite(b); }

/* ---------------------------------------------------------------------------
 * Ciclo de vida e documentos
 * ------------------------------------------------------------------------- */

QX_API(int, qx_abi_version, (void)) { return QX_ABI_VERSION; }

QX_API(Bridge *, qx_create, (void)) {
    Bridge *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    EditorHost host = {.user = b, .show_dialog = show_dialog};
    editor_init(&b->ed, &host);
    bridge_gpu_install();
    return b;
}

QX_API(void, qx_destroy, (Bridge *b)) {
    if (!b) return;
    editor_free(&b->ed);
    px_raster_release(b->composite);
    px_raster_release(b->transform_preview);
    edit_preview_frame_release(&b->layer_frame);
    px_mask_release(b->range_preview);
    free(b->outline);
    free(b->json);
    bridge_gpu_release_cache();
    free(b);
}

QX_API(int, qx_open, (Bridge *b, const char *path)) { return path && editor_open_path(&b->ed, path); }

QX_API(void, qx_new, (Bridge *b, int w, int h, int transparent)) {
    if (w > 0 && h > 0 && w <= PX_MAX_DIM && h <= PX_MAX_DIM)
        editor_new_document(&b->ed, w, h, px_rgba(255, 255, 255, transparent ? 0 : 255), 72);
}

/* Novo documento do diálogo: cor de fundo RGBA (0..255), resolução e nome (UTF-8; vazio = automático). 1 se criou. */
QX_API(int, qx_new_document, (Bridge *b, int w, int h, int r, int g, int blue, int a, float ppi, const char *name)) {
    PxColor8 background = px_rgba((uint8_t)px_clampi(r, 0, 255), (uint8_t)px_clampi(g, 0, 255),
                                  (uint8_t)px_clampi(blue, 0, 255), (uint8_t)px_clampi(a, 0, 255));
    return editor_new_document_named(&b->ed, w, h, background, ppi, name);
}

/* Opções de qx_export e qx_export_estimate; false se algum código estiver fora da faixa
 * (inclusive 16 bits num formato que só grava 8). */
static bool export_options(int format, int quality, int w, int h, int resample, int transparent, int depth,
                           PxExportOptions *o) {
    if (format < 0 || format >= PX_FORMAT_COUNT || resample < 0 || resample >= PX_RESAMPLE_COUNT) return false;
    *o = px_export_defaults((PxImageFormat)format);
    o->quality = quality;
    o->width = w;
    o->height = h;
    o->resample = (PxResample)resample;
    o->transparent = transparent != 0;
    o->depth = depth;
    return px_export_options_valid(o);
}

/* Exporta com as opções do diálogo (w = h = 0: tamanho do documento; depth 8 ou 16 bits por canal).
 * 1 se gravou. */
QX_API(int, qx_export, (Bridge *b, const char *path, int format, int quality, int w, int h, int resample,
                        int transparent, int depth)) {
    PxExportOptions o;
    if (!path || !export_options(format, quality, w, h, resample, transparent, depth, &o)) return 0;
    return editor_export_with(&b->ed, path, &o);
}

/* Tamanho aproximado do arquivo em bytes; -1 sem documento ou com opções inválidas. */
QX_API(double, qx_export_estimate, (Bridge *b, int format, int quality, int w, int h, int resample, int transparent,
                                    int depth)) {
    PxExportOptions o;
    double bytes = 0.0;
    if (!export_options(format, quality, w, h, resample, transparent, depth, &o) ||
        !editor_export_estimate(&b->ed, &o, &bytes))
        return -1.0;
    return bytes;
}

/* exporting: 0 salva o projeto (o documento passa a apontar para ele), 1 exporta imagem, 2 salva uma cópia. */
QX_API(int, qx_save, (Bridge *b, const char *path, int exporting)) {
    if (!path) return 0;
    if (exporting == 2) return editor_save_copy_path(&b->ed, path);
    return exporting ? editor_export_path(&b->ed, path) : editor_save_path(&b->ed, path);
}

/* Recuperação (especificacao/19): cópia silenciosa da sessão `index`; abrir a cópia como alterada. */
QX_API(int, qx_save_recovery, (Bridge *b, int index, const char *path)) {
    return editor_save_recovery(&b->ed, index, path);
}

QX_API(int, qx_open_recovery, (Bridge *b, const char *path, const char *original, const char *name)) {
    return editor_open_recovery(&b->ed, path, original, name);
}

QX_API(void, qx_activate, (Bridge *b, int index)) { editor_activate(&b->ed, index); }

QX_API(int, qx_close, (Bridge *b, int index, int force)) { return editor_close(&b->ed, index, force != 0); }

QX_API(void, qx_command, (Bridge *b, int cmd)) {
    command_run(&b->ed, (CommandId)cmd);
    if (b->ed.preview.active) preview_update(&b->ed);
}

/* Diálogo pedido pelo editor desde a última consulta (EdDialog); 0 = nenhum. */
QX_API(int, qx_dialog, (Bridge *b)) {
    int dialog = b->dialog;
    b->dialog = 0;
    return dialog;
}

QX_API(void, qx_modal, (Bridge *b, int on)) { b->ed.modal = on != 0; }

/* ---------------------------------------------------------------------------
 * Entrada
 * ------------------------------------------------------------------------- */

QX_API(void, qx_viewport, (Bridge *b, float w, float h)) {
    if (!finite2(w, h)) return;
    editor_set_viewport(&b->ed, w, h);
    editor_update(&b->ed);
}

/* Navegador (especificacao/21): zoom (≤ 0 = manter) e o ponto da imagem que fica no centro da área. */
QX_API(void, qx_view, (Bridge *b, float zoom, float center_x, float center_y)) {
    Session *s = editor_session(&b->ed);
    if (!s || !finite2(center_x, center_y) || !isfinite(zoom)) return;
    if (zoom > 0) s->view.zoom = px_clampf(zoom, VIEW_ZOOM_MIN, VIEW_ZOOM_MAX);
    float cx = px_clampf(center_x, 0.0f, (float)s->doc->width), cy = px_clampf(center_y, 0.0f, (float)s->doc->height);
    s->view.pan_x = b->ed.viewport_w * 0.5f - cx * s->view.zoom;
    s->view.pan_y = b->ed.viewport_h * 0.5f - cy * s->view.zoom;
    s->fit_pending = false;
    editor_update(&b->ed);
}

QX_API(void, qx_tool, (Bridge *b, int tool)) {
    if (tool >= 0 && tool < TOOL_COUNT) editor_set_tool(&b->ed, (ToolId)tool);
}

static void pointer_event(Bridge *b, int kind, float x, float y, int button, int mods) {
    if (!finite2(x, y)) return;
    switch (kind) {
    case POINTER_PRESS: editor_pointer_press(&b->ed, x, y, (EdButton)button, mods); break;
    case POINTER_DRAG: editor_pointer_move(&b->ed, x, y, mods, true); break;
    case POINTER_RELEASE:
        editor_pointer_release(&b->ed, x, y, (EdButton)button, mods);
        editor_flush_pending(&b->ed);
        break;
    case POINTER_HOVER: editor_pointer_move(&b->ed, x, y, mods, false); break;
    default: break;
    }
}

QX_API(void, qx_pointer, (Bridge *b, int kind, float x, float y, int button, int mods)) {
    editor_set_pressure(&b->ed, 1.0f);
    pointer_event(b, kind, x, y, button, mods);
}

/* Como qx_pointer, com a pressão da caneta (0..1; fora da faixa ou NaN conta como 1). */
QX_API(void, qx_pointer_pressure, (Bridge *b, int kind, float x, float y, int button, int mods, float pressure)) {
    editor_set_pressure(&b->ed, pressure);
    pointer_event(b, kind, x, y, button, mods);
}

QX_API(void, qx_scroll, (Bridge *b, float x, float y, float amount)) {
    if (finite2(x, y) && isfinite(amount)) editor_scroll(&b->ed, x, y, amount);
}

QX_API(void, qx_key, (Bridge *b, int key, int mods)) { editor_key(&b->ed, key, mods); }

QX_API(void, qx_space, (Bridge *b, int down)) { editor_set_space(&b->ed, down != 0); }

QX_API(void, qx_color, (Bridge *b, int bg, int r, int g, int blue)) {
    PxColor8 c = px_rgba((uint8_t)px_clampi(r, 0, 255), (uint8_t)px_clampi(g, 0, 255),
                         (uint8_t)px_clampi(blue, 0, 255), 255);
    if (bg) b->ed.ts.bg = c;
    else b->ed.ts.fg = c;
}

/* Opção da ferramenta ativa, pelo nome usado em "settings" do estado. */
/* Paradas do degradê da ferramenta: count 0 volta às cores da frente e do fundo; senão
 * count × (posição, R, G, B, A) em 0..1, posições em ordem (especificacao/19). */
QX_API(int, qx_gradient_stops, (Bridge *b, int count, const float *values)) {
    PxGradient g;
    memset(&g, 0, sizeof g);
    if (count != 0) {
        if (count < 2 || count > PX_GRADIENT_MAX_STOPS || !values) return 0;
        g.count = count;
        for (int i = 0; i < count; ++i) {
            g.stops[i].position = values[i * 5];
            for (int c = 0; c < 4; ++c) g.stops[i].color[c] = values[i * 5 + 1 + c];
        }
        if (!px_gradient_valid(&g)) return 0;
    }
    b->ed.ts.gradient_stops = g;
    return 1;
}

QX_API(void, qx_setting, (Bridge *b, const char *name, float value)) {
    ed_setting_set(&b->ed, name, value); /* nome, tipo e faixa na tabela de editor/editor_settings.c */
}

/* ---------------------------------------------------------------------------
 * Camadas, histórico e geometria
 * ------------------------------------------------------------------------- */

QX_API(void, qx_layer, (Bridge *b, int index, int op, float value, const char *text)) {
    Session *s = editor_session(&b->ed);
    if (!s || index < 0 || index >= s->doc->layer_count || !isfinite(value)) return;
    switch (op) {
    case LAYER_SELECT: edit_layer_select(&b->ed, index); break;
    case LAYER_VISIBLE: edit_layer_set_visible(&b->ed, index, value != 0); break;
    case LAYER_LOCKED: edit_layer_set_locked(&b->ed, index, value != 0); break;
    case LAYER_OPACITY:
        edit_layer_set_opacity(&b->ed, index, px_clampf(value, 0, 1));
        editor_flush_pending(&b->ed);
        break;
    case LAYER_BLEND:
        if (value >= 0 && value < PX_BLEND_COUNT) edit_layer_set_blend(&b->ed, index, (PxBlendMode)(int)value);
        break;
    case LAYER_RENAME:
        if (text) edit_layer_rename(&b->ed, index, text);
        break;
    case LAYER_PICK_TOGGLE: edit_layer_pick(&b->ed, index, ED_PICK_TOGGLE); break; /* Ctrl+clique */
    case LAYER_PICK_RANGE: edit_layer_pick(&b->ed, index, ED_PICK_RANGE); break;   /* Shift+clique */
    default: break;
    }
}

/* Várias camadas (especificacao/21): op 0 vincular, 1 desvincular, 2 alinhar (how = EdAlign),
 * 3 distribuir (how = EdAlign), 4 excluir as escolhidas. 1 se o documento mudou. */
QX_API(int, qx_layers, (Bridge *b, int op, int how)) {
    if (b->ed.modal || b->ed.dragging) return 0;
    switch (op) {
    case 0: return edit_layers_link(&b->ed, true);
    case 1: return edit_layers_link(&b->ed, false);
    case 2: return how >= 0 && how < ED_ALIGN_COUNT && edit_layers_align(&b->ed, (EdAlign)how);
    case 3: return how >= 0 && how < ED_ALIGN_COUNT && edit_layers_distribute(&b->ed, (EdAlign)how);
    case 4: return edit_layers_delete(&b->ed);
    default: return 0;
    }
}

QX_API(void, qx_history, (Bridge *b, int index)) { edit_goto_state(&b->ed, index); }

QX_API(int, qx_transform, (Bridge *b, double sx, double sy, double degrees, int dx, int dy)) {
    PxTransform transform = {sx, sy, degrees};
    return edit_layer_transform(&b->ed, &transform, dx, dy);
}

/* Valid until the next transform-preview call or bridge destruction. A moldura é reaproveitada:
 * qx_transform_preview_area diz o que mudou desde o quadro anterior. */
QX_API(const uint8_t *, qx_transform_preview, (Bridge *b, double sx, double sy, double degrees, int dx, int dy)) {
    PxTransform transform = {sx, sy, degrees};
    px_raster_release(b->transform_preview);
    b->transform_preview = NULL;
    return edit_layer_transform_preview_frame(&b->ed, &transform, dx, dy, &b->layer_frame) ? b->layer_frame.frame->data
                                                                                           : NULL;
}

/* Área {x, y, w, h} refeita no último quadro de qx_transform_preview/qx_transform_quad_preview
 * (o documento inteiro no primeiro); 0 se não houver prévia. */
QX_API(int, qx_transform_preview_area, (Bridge *b, int *rect)) {
    if (!rect || !b->layer_frame.frame) return 0;
    rect[0] = b->layer_frame.changed.x;
    rect[1] = b->layer_frame.changed.y;
    rect[2] = px_rect_is_empty(b->layer_frame.changed) ? 0 : b->layer_frame.changed.w;
    rect[3] = px_rect_is_empty(b->layer_frame.changed) ? 0 : b->layer_frame.changed.h;
    return 1;
}

QX_API(int, qx_insert_rgba,
       (Bridge *b, const uint8_t *data, size_t length, size_t stride, int width, int height, int x, int y,
        const char *name)) {
    return edit_insert_rgba(&b->ed, data, length, stride, width, height, x, y, name);
}

QX_API(void, qx_resize, (Bridge *b, int w, int h, int canvas)) {
    if (w < 1 || h < 1 || w > PX_MAX_DIM || h > PX_MAX_DIM) return;
    if (canvas) edit_resize_canvas(&b->ed, w, h, 1, 1);
    else edit_resize_image(&b->ed, w, h, PX_RESAMPLE_BICUBIC);
}

/* ---------------------------------------------------------------------------
 * Prévia de efeitos
 * ------------------------------------------------------------------------- */

QX_API(void, qx_effect_set, (Bridge *b, const char *name, float value)) {
    if (name && b->ed.preview.active && px_effect_set(&b->ed.preview.fx, name, value)) preview_update(&b->ed);
}

QX_API(void, qx_effect_curve, (Bridge *b, int channel, const float *xy, int count)) {
    if (!b->ed.preview.active || !xy || channel < 0 || channel >= PX_CURVE_CHANNELS || count < 2 ||
        count > PX_CURVE_MAX_POINTS)
        return;
    if (!px_effect_info(b->ed.preview.fx.kind)->uses_curves) return;
    px_curve_set(&b->ed.preview.fx.curve[channel], xy, count);
    preview_update(&b->ed);
}

/* 256 valores de saída da curva; o buffer vale até a próxima chamada. */
QX_API(const unsigned char *, qx_effect_curve_lut, (Bridge *b, int channel)) {
    if (channel < 0 || channel >= PX_CURVE_CHANNELS) return NULL;
    px_curve_lut(&b->ed.preview.fx.curve[channel], b->curve_lut);
    return b->curve_lut;
}

QX_API(void, qx_effect_end, (Bridge *b, int commit)) {
    if (commit) preview_commit(&b->ed);
    else preview_cancel(&b->ed);
}

/* Prévia em fatias: a partir daqui cada mudança calcula até `budget_ms` ms de blocos (os da
 * vista primeiro) e a interface pede o resto chamando de novo; 0 volta a calcular tudo de uma
 * vez. Devolve 1 enquanto faltarem blocos. Confirmar sempre termina a prévia inteira. */
QX_API(int, qx_effect_step, (Bridge *b, int budget_ms)) {
    return budget_ms >= 0 && preview_step(&b->ed, budget_ms);
}

/* Caixa "Visualizar": desligada, a camada volta aos pixels originais até religar ou confirmar.
 * Na edição de uma camada de ajuste a prévia é a própria camada e não se desliga. */
QX_API(void, qx_effect_preview, (Bridge *b, int enabled)) {
    EffectPreview *p = &b->ed.preview;
    if (!p->active || p->document_before) return;
    p->enabled = enabled != 0;
    preview_update(&b->ed);
}

/* ---------------------------------------------------------------------------
 * Buffers de apresentação: pertencem ao motor e valem até a próxima chamada
 * ------------------------------------------------------------------------- */

/*
 * Máscara rápida: o que está fora da seleção aparece sob vermelho a 50%. É só
 * apresentação: o documento não muda (por isso a imagem de qx_pixels não é a
 * composição pura enquanto a máscara rápida estiver ligada).
 */
static void tint_quick_mask(const PxDocument *d, PxRaster *out, PxRect area) {
    for (int y = area.y; y < area.y + area.h; ++y)
        for (int x = area.x; x < area.x + area.w; ++x) {
            float tint = 0.5f * (1.0f - px_doc_selection_weight(d, x, y));
            if (tint <= 0.0f) continue;
            uint8_t *p = px_raster_at(out, x, y);
            float dst[4] = {px_unit(p[0]), px_unit(p[1]), px_unit(p[2]), px_unit(p[3])};
            const float red[4] = {1.0f, 0.0f, 0.0f, tint};
            px_blend_over(PX_BLEND_NORMAL, dst, red);
            for (int c = 0; c < 4; ++c) p[c] = px_byte(dst[c]);
        }
}

/* Refinar seleção (especificacao/24): a imagem × seleção sobre preto ou branco, só na tela. */
static void present_refine(const PxDocument *d, PxRaster *out, PxRect area, EditRefineView view) {
    if (view == EDIT_REFINE_VIEW_OVERLAY) {
        tint_quick_mask(d, out, area);
        return;
    }
    const float back = view == EDIT_REFINE_VIEW_WHITE ? 1.0f : 0.0f;
    for (int y = area.y; y < area.y + area.h; ++y)
        for (int x = area.x; x < area.x + area.w; ++x) {
            uint8_t *p = px_raster_at(out, x, y);
            const float a = px_unit(p[3]) * px_doc_selection_weight(d, x, y);
            for (int c = 0; c < 3; ++c) p[c] = px_byte(px_unit(p[c]) * a + back * (1.0f - a));
            p[3] = 255;
        }
}

/* Imagem composta do documento ativo (RGBA, largura × altura). Só a região alterada é recomposta. */
QX_API(const unsigned char *, qx_pixels, (Bridge *b)) {
    Session *s = editor_session(&b->ed);
    if (!s) return NULL;
    const PxDocument *d = s->doc;
    PxRect area;
    bool all;
    bool dirty = session_take_dirty(s, &area, &all);
    if (!b->composite || b->session != s->id || b->composite->width != d->width ||
        b->composite->height != d->height) {
        px_raster_release(b->composite);
        b->composite = px_raster_new(d->width, d->height);
        all = dirty = true;
        b->frame_reset = b->frame + 1; /* quem conhece um quadro anterior copia tudo */
    }
    /* Versão nova sem área suja = session_invalidate com área vazia: quem mudou pixels
     * informa onde (session_invalidate/_all), e área vazia quer dizer que nada visível mudou
     * (ex.: soltar um traço já desenhado, mover o ponteiro sem carimbo novo). */
    b->session = s->id;
    b->version = s->version;
    if (dirty) {
        area = px_rect_intersect(all ? px_doc_rect(d) : area, px_doc_rect(d));
        if (!px_rect_is_empty(area)) {
            px_composite_region(d, area, px_raster_at(b->composite, area.x, area.y), (size_t)d->width * 4);
            const RefinePreview *refine = &b->ed.refine_preview;
            if (refine->active && refine->session_id == s->id && refine->view != EDIT_REFINE_VIEW_ANTS)
                present_refine(d, b->composite, area, (EditRefineView)refine->view);
            else if (s->quick_mask)
                tint_quick_mask(d, b->composite, area);
        }
        b->frame++;
        b->frame_area[b->frame % PX_ARRAY_LEN(b->frame_area)] = area;
    }
    return b->composite->data;
}

/*
 * A mesma imagem de qx_pixels, mais o que mudou para quem já tem uma cópia: *frame entra
 * com o último quadro copiado (0 = nenhum) e sai com o atual; rect = {x, y, w, h} da área
 * a copiar de novo (w = 0: nada mudou; o documento inteiro se a cópia for de outro
 * documento, de outro tamanho ou antiga demais).
 */
QX_API(const unsigned char *, qx_pixels_since, (Bridge *b, unsigned *frame, int *rect)) {
    const unsigned char *pixels = qx_pixels(b);
    if (!pixels || !frame || !rect) return pixels;
    const PxDocument *d = editor_session(&b->ed)->doc;
    uint32_t since = *frame, ring = (uint32_t)PX_ARRAY_LEN(b->frame_area);
    PxRect area = px_rect(0, 0, 0, 0);
    if (since == 0 || since < b->frame_reset || since > b->frame || b->frame - since > ring)
        area = px_doc_rect(d);
    else
        for (uint32_t f = since + 1; f <= b->frame && f > since; ++f)
            area = px_rect_union(area, b->frame_area[f % ring]);
    area = px_rect_intersect(area, px_doc_rect(d));
    rect[0] = area.x;
    rect[1] = area.y;
    rect[2] = px_rect_is_empty(area) ? 0 : area.w;
    rect[3] = px_rect_is_empty(area) ? 0 : area.h;
    *frame = b->frame;
    return pixels;
}

/* Miniatura QX_THUMB_SIZE² da camada, centralizada e sem deformar. */
QX_API(const unsigned char *, qx_thumb, (Bridge *b, int index)) {
    Session *s = editor_session(&b->ed);
    if (!s || index < 0 || index >= s->doc->layer_count) return NULL;
    const PxRaster *r = s->doc->layers[index].pixels;
    const int size = QX_THUMB_SIZE;
    memset(b->thumb, 0, sizeof b->thumb);
    float k = (float)size / (float)px_maxi(r->width, r->height);
    int w = px_clampi((int)((float)r->width * k), 1, size), h = px_clampi((int)((float)r->height * k), 1, size);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            memcpy(b->thumb + (((y + (size - h) / 2) * size) + x + (size - w) / 2) * 4,
                   px_raster_at(r, (int)((int64_t)x * r->width / w), (int)((int64_t)y * r->height / h)), 4);
    return b->thumb;
}

/* Segmentos (x0, y0, x1, y1) do contorno da seleção; refeito quando o histórico muda ou
 * quando uma ferramenta mostra a seleção ainda em construção (seleção rápida). */
QX_API(const float *, qx_outline, (Bridge *b, int *count)) {
    Session *s = editor_session(&b->ed);
    if (!count) return NULL;
    *count = 0;
    if (!s) return NULL;
    uint32_t serial = px_history_serial(&s->history);
    if (b->outline_serial != serial || b->outline_session != s->id || b->outline_preview != s->selection_preview) {
        free(b->outline);
        b->outline = NULL;
        b->outline_count = s->doc->selection ? px_mask_outline(s->doc->selection, &b->outline) : 0;
        b->outline_serial = serial;
        b->outline_session = s->id;
        b->outline_preview = s->selection_preview;
    }
    *count = b->outline_count;
    return b->outline;
}

QX_API(const char *, qx_state, (Bridge *b)) { return bridge_state_json(b); }

QX_API(const char *, qx_catalog, (Bridge *b)) { return bridge_catalog_json(b); }
