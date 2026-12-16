#include "editor/edit_smart.h"
#include "editor/edit_limits.h"
#include "core/px_smart.h"

static bool fail(Editor *ed, const char *message) {
    editor_message(ed, "%s", message);
    return false;
}

/* Sessão pronta para uma operação de camada, ou NULL com aviso. */
static Session *ready(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) {
        fail(ed, "Abra um documento antes de usar objetos inteligentes.");
        return NULL;
    }
    if (ed->dragging || ed->preview.active || ed->liquify.active) {
        fail(ed, "Conclua a operação atual antes de mudar o objeto inteligente.");
        return NULL;
    }
    return s;
}

bool edit_layer_to_smart(Editor *ed) {
    Session *s = ready(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    PxLayer *l = px_doc_active_layer(d);
    if (l->smart) return fail(ed, "A camada já é um objeto inteligente.");
    if (l->kind != PX_LAYER_RASTER) return fail(ed, "Só camadas de pixels viram objeto inteligente.");
    if (l->source) return fail(ed, "Rasterize a camada de texto antes de convertê-la em objeto inteligente.");
    if (l->locked || px_doc_layer_locked(d, d->active)) return fail(ed, "Desbloqueie a camada antes de convertê-la.");
    PxRect box;
    if (!px_raster_content_bounds(l->pixels, &box)) return fail(ed, "A camada está vazia: não há conteúdo para guardar.");
    PxRaster *original = px_raster_crop(l->pixels, box);
    double quad[8];
    px_smart_rect_quad(box.x, box.y, box.w, box.h, quad);
    PxSmart *smart = px_smart_new(original, quad);
    px_raster_release(original);
    if (!smart) return fail(ed, "Não foi possível converter a camada.");
    editor_flush_pending(ed);
    px_layer_set_smart(l, smart); /* os pixels já são o original no lugar: nada a gerar */
    ed->last_paint_valid = false;
    session_commit(s, "Converter em objeto inteligente");
    editor_status(ed, "\"%s\" é um objeto inteligente: transformações partem do original (%d × %d px).", l->name,
                  box.w, box.h);
    return true;
}

/* Cantos do novo conteúdo: mesma homografia do anterior, centrado no mesmo ponto. */
static bool centered_quad(const PxSmart *old, int width, int height, double out[8]) {
    PxQuad q;
    for (int i = 0; i < 4; ++i) {
        q.x[i] = old->quad[i * 2];
        q.y[i] = old->quad[i * 2 + 1];
    }
    double h[9];
    if (!px_quad_homography(&q, h)) return false;
    const double ow = old->original->width, oh = old->original->height;
    const double x0 = (ow - width) / 2.0, y0 = (oh - height) / 2.0;
    const double xs[4] = {x0, x0 + width, x0 + width, x0}, ys[4] = {y0, y0, y0 + height, y0 + height};
    for (int i = 0; i < 4; ++i) {
        const double u = xs[i] / ow, v = ys[i] / oh, den = h[6] * u + h[7] * v + h[8];
        if (!(den > 1e-9)) return false;
        out[i * 2] = (h[0] * u + h[1] * v + h[2]) / den;
        out[i * 2 + 1] = (h[3] * u + h[4] * v + h[5]) / den;
    }
    return true;
}

/* Os cantos (no raster da camada) formam um quadrilátero válido dentro da faixa de posições. */
static bool quad_fits(const PxLayer *l, const double quad[8]) {
    PxQuad q;
    for (int i = 0; i < 4; ++i) {
        q.x[i] = quad[i * 2];
        q.y[i] = quad[i * 2 + 1];
    }
    PxRect r;
    if (px_quad_bounds(&q, &r) != PX_TRANSFORM_OK) return false;
    const int64_t x = (int64_t)l->x + r.x, y = (int64_t)l->y + r.y;
    return x >= -EDITOR_LAYER_OFFSET_LIMIT && y >= -EDITOR_LAYER_OFFSET_LIMIT && x + r.w <= EDITOR_LAYER_OFFSET_LIMIT &&
           y + r.h <= EDITOR_LAYER_OFFSET_LIMIT;
}

bool edit_smart_replace(Editor *ed, PxRaster *content, const char *label) {
    Session *s = ready(ed);
    if (!s) return false;
    PxDocument *d = s->doc;
    PxLayer *l = px_doc_active_layer(d);
    if (!l->smart) return fail(ed, "Escolha um objeto inteligente para substituir o conteúdo.");
    if (l->locked || px_doc_layer_locked(d, d->active)) return fail(ed, "Desbloqueie a camada antes de substituir o conteúdo.");
    if (!content || content->width < 1 || content->height < 1) return fail(ed, "O novo conteúdo está vazio.");
    double quad[8];
    PxSmart *placed = NULL;
    if (centered_quad(l->smart, content->width, content->height, quad) && quad_fits(l, quad))
        placed = px_smart_new(content, quad);
    if (!placed) placed = px_smart_replaced(l->smart, content); /* mesmos cantos */
    PxRaster *pixels = NULL;
    PxRect r;
    PxTransformResult result = placed ? px_smart_render(placed, PX_TRANSFORM_SMOOTH, &pixels, &r) : PX_TRANSFORM_INVALID;
    if (result != PX_TRANSFORM_OK) {
        px_smart_release(placed);
        return fail(ed, result == PX_TRANSFORM_TOO_LARGE ? "O novo conteúdo excede o limite de 20000 pixels por lado."
                        : result == PX_TRANSFORM_NO_MEMORY ? "Não há memória suficiente para substituir o conteúdo."
                                                           : "Não foi possível pôr o novo conteúdo no lugar do anterior.");
    }
    PxSmart *local = px_smart_transformed(placed, (const double[6]){1, 0, 0, 1, -r.x, -r.y});
    px_smart_release(placed);
    if (!local) {
        px_raster_release(pixels);
        return fail(ed, "Não foi possível pôr o novo conteúdo no lugar do anterior.");
    }
    editor_flush_pending(ed);
    PxMask *mask = l->mask ? px_mask_crop_fill(l->mask, r, l->mask_default) : NULL;
    const int x = px_layer_offset_clamp((int64_t)l->x + r.x, r.w), y = px_layer_offset_clamp((int64_t)l->y + r.y, r.h);
    px_layer_set_content(l, pixels, mask, x, y);
    px_layer_set_smart(l, local);
    ed->crop.active = false;
    ed->last_paint_valid = false;
    session_commit(s, label && label[0] ? label : "Substituir conteúdo");
    return true;
}

PxRaster *edit_smart_content(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    const PxLayer *l = px_doc_active_layer(s->doc);
    return l->smart ? px_raster_retain(l->smart->original) : NULL;
}
