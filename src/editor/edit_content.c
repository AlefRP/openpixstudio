#include "editor/edit_content.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_content.h"

#define FILL_SEED 0x5EEDu /* determinístico: o mesmo gesto dá o mesmo resultado */

/* Camada ativa pronta para receber pixels; NULL com o motivo na barra de status. */
static Session *begin(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active || ed->style_preview.active) {
        editor_status(ed, "Conclua a operação atual antes de continuar.");
        return NULL;
    }
    if (!editor_require_unlocked(ed)) return NULL; /* bloqueada, texto, grupo ou ajuste */
    return s;
}

/* a → b com peso e, em alfa não premultiplicado. */
static void mix(uint8_t *a, const uint8_t *b, float e) {
    if (e >= 1.0f) {
        memcpy(a, b, 4);
        return;
    }
    const float aa = a[3] / 255.0f, ba = b[3] / 255.0f, alpha = aa + (ba - aa) * e;
    for (int c = 0; c < 3; ++c)
        a[c] = alpha > 0.0f ? px_byte((a[c] / 255.0f * aa * (1.0f - e) + b[c] / 255.0f * ba * e) / alpha) : 0;
    a[3] = px_byte(alpha);
}

bool edit_content_aware_fill(Editor *ed) {
    Session *s = begin(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    PxRect hole_rect;
    if (!d->selection || !px_mask_bounds(d->selection, &hole_rect)) {
        editor_status(ed, "Selecione a área a preencher.");
        return false;
    }
    hole_rect = px_rect_intersect(hole_rect, px_doc_rect(d));
    const int margin = px_clampi(px_maxi(hole_rect.w, hole_rect.h), 48, 512);
    PxRect window = px_rect_intersect(
        px_rect(hole_rect.x - margin, hole_rect.y - margin, hole_rect.w + 2 * margin, hole_rect.h + 2 * margin),
        px_doc_rect(d));
    if ((int64_t)window.w * window.h > EDIT_CONTENT_FILL_MAX_AREA) {
        editor_status(ed, "Seleção grande demais para preencher pelo conteúdo.");
        return false;
    }
    editor_flush_pending(ed);
    if (!px_doc_prepare_layer_edit(d, d->active)) return false;
    PxLayer *l = px_doc_active_layer(d);
    const PxRect local = px_rect(window.x - l->x, window.y - l->y, window.w, window.h);
    PxRaster *work = px_raster_crop(l->pixels, local);
    const size_t n = (size_t)window.w * (size_t)window.h;
    uint8_t *hole = px_malloc(n);
    float *weight = px_malloc(n * sizeof(float));
    for (int y = 0; y < window.h; ++y)
        for (int x = 0; x < window.w; ++x) {
            const float e = px_doc_selection_weight(d, window.x + x, window.y + y);
            weight[(size_t)y * window.w + x] = e;
            hole[(size_t)y * window.w + x] = e > 0.0f;
        }
    const bool ok = px_inpaint(work, hole, NULL, FILL_SEED);
    if (ok) {
        for (int y = 0; y < window.h; ++y)
            for (int x = 0; x < window.w; ++x) {
                const size_t i = (size_t)y * window.w + x;
                if (hole[i]) mix(px_raster_at(l->pixels, local.x + x, local.y + y), px_raster_at(work, x, y), weight[i]);
            }
        session_commit_area(s, "Preencher sensível ao conteúdo", hole_rect);
    } else {
        editor_status(ed, "Não há área de origem suficiente em volta da seleção.");
    }
    free(hole);
    free(weight);
    px_raster_release(work);
    return ok;
}

bool edit_content_aware_scale(Editor *ed, int width, int height, bool protect_selection) {
    Session *s = begin(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    PxLayer *l = px_doc_active_layer(d);
    if (l->mask) {
        editor_status(ed, "Aplique ou remova a máscara da camada antes de escalar pelo conteúdo.");
        return false;
    }
    PxRect box;
    if (!px_raster_content_bounds(l->pixels, &box)) {
        editor_status(ed, "A camada está vazia.");
        return false;
    }
    if (width < 1 || height < 1 || width > PX_MAX_DIM || height > PX_MAX_DIM ||
        (float)width > PX_SEAM_MAX_FACTOR * (float)box.w || (float)height > PX_SEAM_MAX_FACTOR * (float)box.h) {
        editor_status(ed, "Use de 1 pixel até o dobro do conteúdo (%d × %d) por vez.", box.w, box.h);
        return false;
    }
    if (width == box.w && height == box.h) return false;
    PxRaster *crop = px_raster_crop(l->pixels, box);
    uint8_t *protect = NULL;
    if (protect_selection && d->selection) {
        protect = px_malloc((size_t)box.w * (size_t)box.h);
        for (int y = 0; y < box.h; ++y)
            for (int x = 0; x < box.w; ++x)
                protect[(size_t)y * box.w + x] = px_mask_get(d->selection, l->x + box.x + x, l->y + box.y + y);
    }
    PxRaster *out = px_seam_carve(crop, width, height, protect);
    free(protect);
    px_raster_release(crop);
    if (!out) return false;
    editor_flush_pending(ed);
    const int64_t cx2 = 2 * (int64_t)(l->x + box.x) + box.w, cy2 = 2 * (int64_t)(l->y + box.y) + box.h;
    px_raster_release(l->pixels);
    l->pixels = out;
    l->x = px_layer_offset_clamp((cx2 - width) / 2, width);
    l->y = px_layer_offset_clamp((cy2 - height) / 2, height);
    session_invalidate_all(s);
    session_commit(s, "Escala sensível ao conteúdo");
    return true;
}
