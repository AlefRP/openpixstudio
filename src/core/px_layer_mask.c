#include "px_layer_mask.h"

#include <string.h>

static PxLayer *layer_at(PxDocument *d, int index) {
    return (index >= 0 && index < d->layer_count) ? &d->layers[index] : NULL;
}

bool px_layer_mask_add(PxDocument *d, int index, PxMaskInit init) {
    PxLayer *l = layer_at(d, index);
    if (!l || (l->kind==PX_LAYER_GROUP || px_doc_layer_locked(d,index)) || l->mask) return false;
    if (init == PX_MASK_FROM_SELECTION && !d->selection) init = PX_MASK_REVEAL_ALL;

    px_doc_grow_layer_to_canvas(d, index);
    const int w = l->pixels->width, h = l->pixels->height;
    l->mask_default = init == PX_MASK_REVEAL_ALL ? 255 : 0;
    l->mask = px_mask_new_filled(w, h, l->mask_default);
    l->mask_enabled = true;
    if (init == PX_MASK_FROM_SELECTION) {
        /* a seleção está em coordenadas do documento; a máscara, nas do raster */
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                l->mask->data[(size_t)y * w + x] = px_mask_get(d->selection, x + l->x, y + l->y);
    }
    return true;
}

bool px_layer_mask_remove(PxDocument *d, int index) {
    PxLayer *l = layer_at(d, index);
    if (!l || (l->kind==PX_LAYER_GROUP || px_doc_layer_locked(d,index)) || !l->mask) return false;
    px_mask_release(l->mask);
    l->mask = NULL;
    l->mask_enabled = true;
    l->mask_default = 255;
    return true;
}

bool px_layer_mask_apply(PxDocument *d, int index) {
    PxLayer *l = layer_at(d, index);
    if (!l || !l->mask || (!px_layer_accepts_pixels(l) || px_doc_layer_locked(d,index))) return false;
    px_raster_make_unique(&l->pixels);
    size_t n = (size_t)l->pixels->width * (size_t)l->pixels->height;
    for (size_t i = 0; i < n; ++i) {
        uint8_t *alpha = l->pixels->data + i * 4u + 3;
        *alpha = (uint8_t)(((unsigned)*alpha * l->mask->data[i] + 127u) / 255u);
    }
    return px_layer_mask_remove(d, index);
}

bool px_layer_mask_invert(PxDocument *d, int index) {
    PxLayer *l = layer_at(d, index);
    if (!l || (l->kind==PX_LAYER_GROUP || px_doc_layer_locked(d,index)) || !l->mask) return false;
    px_mask_make_unique(&l->mask);
    px_mask_invert(l->mask);
    l->mask_default = (uint8_t)(255 - l->mask_default);
    return true;
}

bool px_doc_prepare_mask_edit(PxDocument *d, int index) {
    PxLayer *l = layer_at(d, index);
    if (!l || (l->kind==PX_LAYER_GROUP || px_doc_layer_locked(d,index)) || !l->mask) return false;
    px_doc_grow_layer_to_canvas(d, index);
    px_mask_make_unique(&l->mask);
    return true;
}

bool px_layer_mask_fill(PxDocument *d, int index, uint8_t value, PxRect *dirty) {
    if (!px_doc_prepare_mask_edit(d, index)) return false;
    PxLayer *l = &d->layers[index];
    px_mask_invalidate(l->mask); /* escreve direto em data mais abaixo */
    PxRect area = px_doc_rect(d);
    PxRect selected;
    if (px_doc_selection_bounds(d, &selected)) area = px_rect_intersect(area, selected);
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            float w = px_doc_selection_weight(d, x, y);
            if (w <= 0.0f) continue;
            uint8_t *m = l->mask->data + (size_t)(y - l->y) * l->mask->width + (x - l->x);
            *m = (uint8_t)((float)*m + ((float)value - (float)*m) * w + 0.5f);
        }
    }
    if (dirty) *dirty = area;
    return true;
}

PxMask *px_layer_mask_as_selection(const PxDocument *d, int index) {
    if (index < 0 || index >= d->layer_count || !d->layers[index].mask) return NULL;
    const PxLayer *l = &d->layers[index];
    return px_mask_crop_fill(l->mask, px_rect(-l->x, -l->y, d->width, d->height), l->mask_default);
}
