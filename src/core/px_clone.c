#include "px_clone.h"

#include <math.h>
#include <string.h>

bool px_clone_begin(PxCloneStroke *s, PxDocument *d, const PxBrush *brush, int source_dx, int source_dy) {
    if (!s) return false;
    memset(s, 0, sizeof *s);
    if (!d || !brush || d->active < 0 || d->active >= d->layer_count) return false;
    if (!isfinite(brush->size) || !isfinite(brush->hardness) || !isfinite(brush->opacity) ||
        !isfinite(brush->flow) || !isfinite(brush->spacing)) return false;
    /* Keep signed sample-coordinate additions bounded independently of callers. */
    if (source_dx < -2 * PX_MAX_DIM || source_dx > 2 * PX_MAX_DIM ||
        source_dy < -2 * PX_MAX_DIM || source_dy > 2 * PX_MAX_DIM) return false;
    PxLayer *layer = px_doc_active_layer(d);
    if (!px_layer_accepts_pixels(layer)) return false;
    s->original = px_raster_retain(layer->pixels);
    s->original_mask = px_mask_retain(layer->mask);
    s->original_x = layer->x;
    s->original_y = layer->y;
    s->document = d;
    if (!px_stroke_begin(&s->paint, d, brush, PX_PAINT_CLONE, px_rgba(0, 0, 0, 0))) {
        px_raster_release(s->original);
        px_mask_release(s->original_mask);
        memset(s, 0, sizeof *s);
        return false;
    }
    s->paint.sample_dx = source_dx;
    s->paint.sample_dy = source_dy;
    return true;
}

void px_clone_to(PxCloneStroke *s, PxDocument *d, float x, float y) {
    if (!s || !d || d != s->document || !s->paint.active || !isfinite(x) || !isfinite(y)) return;
    if (fabsf(x) > 4.0f * PX_MAX_DIM || fabsf(y) > 4.0f * PX_MAX_DIM) return;
    px_stroke_to(&s->paint, d, x, y);
}

PxRect px_clone_take_dirty(PxCloneStroke *s) { return px_stroke_take_dirty(&s->paint); }
bool px_clone_changed(const PxCloneStroke *s) { return s && s->paint.changed; }
void px_clone_end(PxCloneStroke *s) {
    if (!s) return;
    if (s->paint.active && !s->paint.changed) {
        PxLayer *layer = &s->document->layers[s->paint.layer];
        px_layer_set_content(layer, s->original, s->original_mask, s->original_x, s->original_y);
        s->original = NULL;
        s->original_mask = NULL;
    }
    px_raster_release(s->original);
    px_mask_release(s->original_mask);
    px_stroke_end(&s->paint);
    memset(s, 0, sizeof *s);
}
