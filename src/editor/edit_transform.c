#include "editor/edit_transform.h"
#include "core/px_composite.h"
#include "core/px_smart.h"

#include <math.h>
#include <string.h>

static bool fail(Editor *ed, const char *message) {
    editor_message(ed, "%s", message);
    return false;
}

/* Camada de pixels que pode ser transformada: comum ou objeto inteligente (não texto). */
static bool transformable(const PxDocument *d) {
    const PxLayer *l = &d->layers[d->active];
    const bool smart = l->smart && l->kind == PX_LAYER_RASTER && !l->locked && !l->source;
    return (px_layer_accepts_pixels(l) || smart) && !px_doc_layer_locked(d, d->active);
}

/*
 * Objeto inteligente (especificacao/32): o retângulo atual da camada vai para `q`
 * (documento). Os cantos do original seguem a mesma homografia e os pixels são gerados
 * de novo a partir dele, sem acumular perda. A máscara é levada como numa camada comum
 * e recortada para o novo retângulo. *smart recebe os cantos relativos ao novo raster.
 */
static PxTransformResult smart_prepare(const PxLayer *layer, const PxQuad *q, PxRaster **pixels, PxMask **mask,
                                       PxRect *target, PxSmart **smart) {
    double h[9];
    if (!px_quad_homography(q, h)) return PX_TRANSFORM_INVALID;
    const double w = layer->pixels->width, hgt = layer->pixels->height;
    double corners[8];
    for (int i = 0; i < 4; ++i) {
        const double u = layer->smart->quad[i * 2] / w, v = layer->smart->quad[i * 2 + 1] / hgt;
        const double den = h[6] * u + h[7] * v + h[8];
        if (!(den > 1e-12)) return PX_TRANSFORM_INVALID; /* canto além do horizonte da perspectiva */
        corners[i * 2] = (h[0] * u + h[1] * v + h[2]) / den;
        corners[i * 2 + 1] = (h[3] * u + h[4] * v + h[5]) / den;
    }
    PxSmart *placed = px_smart_with_quad(layer->smart, corners);
    if (!placed) return PX_TRANSFORM_INVALID;
    PxTransformResult result = px_smart_render(placed, PX_TRANSFORM_SMOOTH, pixels, target);
    if (result == PX_TRANSFORM_OK && layer->mask) {
        PxMask *warped = NULL;
        PxRect mb;
        result = px_mask_warp(layer->mask, q, layer->mask_default, &warped, &mb);
        if (result == PX_TRANSFORM_OK) {
            *mask = px_mask_crop_fill(warped, px_rect(target->x - mb.x, target->y - mb.y, target->w, target->h),
                                      layer->mask_default);
            px_mask_release(warped);
        }
    }
    if (result != PX_TRANSFORM_OK) {
        px_raster_release(*pixels);
        *pixels = NULL;
        px_smart_release(placed);
        return result;
    }
    *smart = px_smart_transformed(placed, (const double[6]){1, 0, 0, 1, -target->x, -target->y});
    px_smart_release(placed);
    if (!*smart) {
        px_raster_release(*pixels);
        px_mask_release(*mask);
        *pixels = NULL;
        *mask = NULL;
        return PX_TRANSFORM_INVALID;
    }
    return PX_TRANSFORM_OK;
}

/* Cantos do raster da camada levados pela escala/rotação em torno do centro (como em
 * px_raster_transform), com (ox, oy) = canto do resultado no documento. */
static PxQuad transform_quad(int width, int height, const PxTransform *t, PxRect bounds, double ox, double oy) {
    const double radians = remainder(t->degrees_clockwise, 360.0) * (3.14159265358979323846 / 180.0);
    double c = cos(radians), s = sin(radians);
    if (fabs(c) < 1e-12) c = 0.0;
    if (fabs(s) < 1e-12) s = 0.0;
    const double a = c * t->scale_x, b = s * t->scale_x, cc = -s * t->scale_y, d = c * t->scale_y;
    const double e = bounds.w / 2.0 - (a * width + cc * height) / 2.0, f = bounds.h / 2.0 - (b * width + d * height) / 2.0;
    const double xs[4] = {0, width, width, 0}, ys[4] = {0, 0, height, height};
    PxQuad q;
    for (int i = 0; i < 4; ++i) {
        q.x[i] = ox + a * xs[i] + cc * ys[i] + e;
        q.y[i] = oy + b * xs[i] + d * ys[i] + f;
    }
    return q;
}

static const char *prepare(Editor *ed, const PxTransform *transform, int dx, int dy,
                           PxRaster **pixels, PxMask **mask, PxRect *target, PxSmart **smart) {
    Session *session = editor_session(ed);
    if (!session) return "Abra um documento antes de transformar uma camada.";
    if (ed->dragging || ed->preview.active)
        return "Conclua a operação atual antes de transformar a camada.";
    PxLayer *layer = px_doc_active_layer(session->doc);
    if (!transformable(session->doc))
        return "Desbloqueie ou rasterize a camada antes de transformá-la.";

    PxRect bounds;
    PxTransformResult result = px_transform_bounds(layer->pixels->width, layer->pixels->height, transform, &bounds);
    if (result == PX_TRANSFORM_INVALID)
        return "Use escalas positivas e valores numéricos válidos para a transformação.";
    if (result != PX_TRANSFORM_OK)
        return "A camada transformada excede o limite de 20000 pixels por lado.";

    int64_t x = (int64_t)layer->x + bounds.x + dx;
    int64_t y = (int64_t)layer->y + bounds.y + dy;
    if (x < -EDITOR_LAYER_OFFSET_LIMIT || y < -EDITOR_LAYER_OFFSET_LIMIT ||
        x + bounds.w > EDITOR_LAYER_OFFSET_LIMIT || y + bounds.h > EDITOR_LAYER_OFFSET_LIMIT)
        return "A posição da camada está além do limite permitido para transformação.";

    if (layer->smart) {
        if (transform->scale_x == 1.0 && transform->scale_y == 1.0 && remainder(transform->degrees_clockwise, 360.0) == 0.0 &&
            dx == 0 && dy == 0) { /* identidade: nada muda */
            *pixels = px_raster_retain(layer->pixels);
            *mask = px_mask_retain(layer->mask);
            *target = px_layer_rect(layer);
            return NULL;
        }
        PxQuad q = transform_quad(layer->pixels->width, layer->pixels->height, transform, bounds, (double)x, (double)y);
        result = smart_prepare(layer, &q, pixels, mask, target, smart);
        if (result == PX_TRANSFORM_INVALID) return "Use escalas positivas e valores numéricos válidos para a transformação.";
        if (result == PX_TRANSFORM_TOO_LARGE) return "A camada transformada excede o limite de 20000 pixels por lado.";
        if (result != PX_TRANSFORM_OK) return "Não há memória suficiente para transformar a camada.";
        return NULL;
    }
    result = px_raster_transform(layer->pixels, transform, PX_TRANSFORM_SMOOTH, pixels);
    if (result != PX_TRANSFORM_OK)
        return "Não há memória suficiente para transformar a camada.";
    if (layer->mask) {
        result = px_mask_transform(layer->mask, transform, layer->mask_default, mask);
        if (result != PX_TRANSFORM_OK) {
            px_raster_release(*pixels);
            *pixels = NULL;
            return "Não há memória suficiente para transformar a máscara da camada.";
        }
    }
    *target = px_rect((int)x, (int)y, bounds.w, bounds.h);
    return NULL;
}

bool edit_layer_transform(Editor *ed, const PxTransform *transform, int dx, int dy) {
    PxRaster *pixels = NULL;
    PxMask *mask = NULL;
    PxSmart *smart = NULL;
    PxRect target;
    const char *error = prepare(ed, transform, dx, dy, &pixels, &mask, &target, &smart);
    if (error) return fail(ed, error);
    Session *session = editor_session(ed);
    PxLayer *layer = px_doc_active_layer(session->doc);
    if (pixels == layer->pixels && target.x == layer->x && target.y == layer->y) {
        px_raster_release(pixels);
        px_mask_release(mask);
        px_smart_release(smart);
        return true;
    }
    editor_flush_pending(ed);
    px_layer_set_content(layer, pixels, mask, target.x, target.y);
    if (smart) px_layer_set_smart(layer, smart);
    ed->crop.active = false;
    ed->last_paint_valid = false;
    session_commit(session, "Transformar camada");
    editor_status(ed, "Camada transformada: %d × %d px", target.w, target.h);
    return true;
}

void edit_preview_frame_release(EditPreviewFrame *f) {
    px_raster_release(f->frame);
    memset(f, 0, sizeof *f);
}

/* Compõe o quadro na moldura: a camada ativa troca de conteúdo (assume pixels e máscara)
 * ou, com unchanged, fica como está. */
static void compose_frame(Session *s, PxRaster *pixels, PxMask *mask, PxRect target, bool unchanged,
                          EditPreviewFrame *f) {
    const PxDocument *d = s->doc;
    const PxRect doc = px_doc_rect(d);
    PxDocument *copy = px_doc_snapshot(d);
    PxRect now = px_rect(0, 0, 0, 0);
    if (!unchanged) {
        now = px_rect_union(px_layer_rect(&d->layers[d->active]), target);
        px_layer_set_content(px_doc_active_layer(copy), pixels, mask, target.x, target.y);
    }
    int halo = px_doc_has_structure(d) ? px_composite_halo(d) : 0;
    if (halo < 0) now = unchanged ? now : doc;
    else if (!px_rect_is_empty(now))
        now = px_rect(now.x - halo, now.y - halo, now.w + 2 * halo, now.h + 2 * halo);
    now = px_rect_intersect(now, doc);
    const bool fresh = !f->frame || f->session != s->id || f->version != s->version || f->layer != d->active ||
                       f->frame->width != d->width || f->frame->height != d->height;
    if (fresh) {
        px_raster_release(f->frame);
        f->frame = px_composite(copy);
        f->changed = doc;
    } else {
        PxRect redo = px_rect_intersect(px_rect_union(f->differs, now), doc);
        if (!px_rect_is_empty(redo))
            px_composite_region(copy, redo, px_raster_at(f->frame, redo.x, redo.y), (size_t)d->width * 4u);
        f->changed = redo;
    }
    f->differs = now;
    f->session = s->id;
    f->version = s->version;
    f->layer = d->active;
    px_doc_free(copy);
}

bool edit_layer_transform_preview_frame(Editor *ed, const PxTransform *transform, int dx, int dy,
                                        EditPreviewFrame *f) {
    PxRaster *pixels = NULL;
    PxMask *mask = NULL;
    PxSmart *smart = NULL;
    PxRect target;
    /* Invalid pointer previews are silent: no modal errors during a drag. */
    if (prepare(ed, transform, dx, dy, &pixels, &mask, &target, &smart)) {
        edit_preview_frame_release(f);
        return false;
    }
    px_smart_release(smart); /* a composição só precisa dos pixels */
    compose_frame(editor_session(ed), pixels, mask, target, false, f);
    return true;
}

PxRaster *edit_layer_transform_preview(Editor *ed, const PxTransform *transform, int dx, int dy) {
    EditPreviewFrame f = {0};
    return edit_layer_transform_preview_frame(ed, transform, dx, dy, &f) ? f.frame : NULL;
}

/* ---------------------------------------------------------------------------
 * Quatro cantos
 * ------------------------------------------------------------------------- */

static PxQuad quad_from(const double v[8]) {
    PxQuad q;
    for (int i = 0; i < 4; ++i) {
        q.x[i] = v[i * 2];
        q.y[i] = v[i * 2 + 1];
    }
    return q;
}

/* Os cantos são exatamente os do retângulo atual: nada a fazer. */
static bool same_rect(const PxQuad *q, PxRect r) {
    const double xs[4] = {r.x, (double)r.x + r.w, (double)r.x + r.w, r.x};
    const double ys[4] = {r.y, r.y, (double)r.y + r.h, (double)r.y + r.h};
    for (int i = 0; i < 4; ++i)
        if (q->x[i] != xs[i] || q->y[i] != ys[i]) return false;
    return true;
}

static const char *quad_message(PxTransformResult result) {
    return result == PX_TRANSFORM_TOO_LARGE ? "A forma transformada excede o limite de 20000 pixels por lado."
           : result == PX_TRANSFORM_NO_MEMORY ? "Não há memória suficiente para transformar."
                                              : "Os cantos precisam formar um quadrilátero convexo, sem lados cruzados.";
}

static const char *prepare_quad(Editor *ed, const double quad[8], PxRaster **pixels, PxMask **mask, PxRect *target,
                                bool *unchanged, PxSmart **smart) {
    Session *session = editor_session(ed);
    *unchanged = false;
    if (!session) return "Abra um documento antes de transformar uma camada.";
    if (ed->dragging || ed->preview.active) return "Conclua a operação atual antes de transformar a camada.";
    if (!quad) return quad_message(PX_TRANSFORM_INVALID);
    PxLayer *layer = px_doc_active_layer(session->doc);
    if (!transformable(session->doc))
        return "Desbloqueie ou rasterize a camada antes de transformá-la.";
    PxQuad q = quad_from(quad);
    PxRect bounds;
    PxTransformResult result = px_quad_bounds(&q, &bounds);
    if (result != PX_TRANSFORM_OK) return quad_message(result);
    if (same_rect(&q, px_layer_rect(layer))) {
        *unchanged = true;
        return NULL;
    }
    if (bounds.x < -EDITOR_LAYER_OFFSET_LIMIT || bounds.y < -EDITOR_LAYER_OFFSET_LIMIT ||
        (int64_t)bounds.x + bounds.w > EDITOR_LAYER_OFFSET_LIMIT ||
        (int64_t)bounds.y + bounds.h > EDITOR_LAYER_OFFSET_LIMIT)
        return "A posição da camada está além do limite permitido para transformação.";
    if (layer->smart) {
        result = smart_prepare(layer, &q, pixels, mask, target, smart);
        return result == PX_TRANSFORM_OK ? NULL : quad_message(result);
    }
    result = px_raster_warp(layer->pixels, &q, PX_TRANSFORM_SMOOTH, pixels, target);
    if (result != PX_TRANSFORM_OK) return quad_message(result);
    if (layer->mask) {
        PxRect mask_bounds;
        result = px_mask_warp(layer->mask, &q, layer->mask_default, mask, &mask_bounds);
        if (result != PX_TRANSFORM_OK) {
            px_raster_release(*pixels);
            *pixels = NULL;
            return quad_message(result);
        }
    }
    return NULL;
}

bool edit_layer_transform_quad(Editor *ed, const double quad[8]) {
    PxRaster *pixels = NULL;
    PxMask *mask = NULL;
    PxSmart *smart = NULL;
    PxRect target;
    bool unchanged;
    const char *error = prepare_quad(ed, quad, &pixels, &mask, &target, &unchanged, &smart);
    if (error) return fail(ed, error);
    if (unchanged) return true;
    Session *session = editor_session(ed);
    editor_flush_pending(ed);
    PxLayer *layer = px_doc_active_layer(session->doc);
    px_layer_set_content(layer, pixels, mask, target.x, target.y);
    if (smart) px_layer_set_smart(layer, smart);
    ed->crop.active = false;
    ed->last_paint_valid = false;
    session_commit(session, "Transformar camada");
    editor_status(ed, "Camada transformada: %d × %d px", target.w, target.h);
    return true;
}

bool edit_layer_transform_quad_preview_frame(Editor *ed, const double quad[8], EditPreviewFrame *f) {
    PxRaster *pixels = NULL;
    PxMask *mask = NULL;
    PxSmart *smart = NULL;
    PxRect target;
    bool unchanged;
    if (prepare_quad(ed, quad, &pixels, &mask, &target, &unchanged, &smart)) {
        edit_preview_frame_release(f);
        return false;
    }
    px_smart_release(smart);
    compose_frame(editor_session(ed), pixels, mask, target, unchanged, f);
    return true;
}

PxRaster *edit_layer_transform_quad_preview(Editor *ed, const double quad[8]) {
    EditPreviewFrame f = {0};
    return edit_layer_transform_quad_preview_frame(ed, quad, &f) ? f.frame : NULL;
}

bool edit_selection_transform_quad(Editor *ed, const double quad[8]) {
    Session *s = editor_session(ed);
    if (!s) return false;
    if (ed->dragging || ed->preview.active) return fail(ed, "Conclua a operação atual antes de transformar a seleção.");
    PxDocument *d = s->doc;
    PxRect area;
    if (!px_doc_selection_bounds(d, &area)) return fail(ed, "Não há seleção para transformar.");
    if (!quad) return fail(ed, quad_message(PX_TRANSFORM_INVALID));
    PxQuad q = quad_from(quad);
    PxRect bounds;
    PxTransformResult result = px_quad_bounds(&q, &bounds);
    if (result != PX_TRANSFORM_OK) return fail(ed, quad_message(result));
    if (same_rect(&q, area)) return true;
    PxMask *source = px_mask_crop(d->selection, area);
    PxMask *warped = NULL;
    result = px_mask_warp(source, &q, 0, &warped, &bounds);
    px_mask_release(source);
    if (result != PX_TRANSFORM_OK) return fail(ed, quad_message(result));
    PxMask *placed = px_mask_crop(warped, px_rect(-bounds.x, -bounds.y, d->width, d->height));
    px_mask_release(warped);
    editor_flush_pending(ed);
    px_doc_apply_selection(d, placed, PX_SEL_REPLACE); /* vazia: fica sem seleção */
    session_commit(s, "Transformar seleção");
    if (!d->selection) editor_status(ed, "A seleção transformada ficou fora da tela e foi removida.");
    return true;
}
