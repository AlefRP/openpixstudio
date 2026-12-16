#include "editor/edit_liquify.h"

#include <string.h>

static void drop(LiquifyState *q) {
    px_raster_release(q->source);
    px_raster_release(q->preview);
    px_liquify_free(q->field);
    memset(q, 0, sizeof *q);
}

static Session *current(Editor *ed) {
    LiquifyState *q = &ed->liquify;
    Session *s = editor_session(ed);
    if (!q->active) return NULL;
    if (!s || s->id != q->session_id || q->layer >= s->doc->layer_count) { /* documento fechado ou trocado */
        drop(q);
        return NULL;
    }
    return s;
}

bool edit_liquify_begin(Editor *ed) {
    if (ed->liquify.active) edit_liquify_end(ed, false);
    Session *s = editor_session(ed);
    if (!s) return false;
    if (ed->dragging || ed->preview.active || ed->style_preview.active || ed->refine_preview.active) {
        editor_status(ed, "Conclua a operação atual antes de liquefazer.");
        return false;
    }
    if (!editor_require_unlocked(ed)) return false;
    const PxDocument *d = s->doc;
    const PxLayer *l = &d->layers[d->active];
    const PxRect area = px_rect_union(px_layer_rect(l), px_doc_rect(d));
    if (area.w > PX_MAX_DIM || area.h > PX_MAX_DIM) {
        editor_status(ed, "Camada grande demais para liquefazer.");
        return false;
    }
    LiquifyState *q = &ed->liquify;
    q->active = true;
    q->session_id = s->id;
    q->layer = d->active;
    q->area = area;
    q->source = px_raster_crop(l->pixels, px_rect(area.x - l->x, area.y - l->y, area.w, area.h));
    q->preview = px_raster_clone(q->source);
    q->field = px_liquify_new(area.w, area.h);
    return true;
}

bool edit_liquify_stroke(Editor *ed, PxLiquifyTool tool, const PxLiquifyBrush *brush, float x0, float y0, float x1,
                         float y1, PxRect *dirty_out) {
    if (dirty_out) *dirty_out = px_rect(0, 0, 0, 0);
    if (!current(ed) || !px_liquify_brush_valid(brush) || (unsigned)tool >= PX_LIQUIFY_TOOL_COUNT) return false;
    LiquifyState *q = &ed->liquify;
    const PxRect dirty = px_liquify_stroke(q->field, tool, brush, x0, y0, x1, y1);
    if (px_rect_is_empty(dirty)) return false;
    px_liquify_render(q->field, q->source, q->preview, dirty);
    if (dirty_out) *dirty_out = dirty;
    return true;
}

bool edit_liquify_reset(Editor *ed) {
    if (!current(ed)) return false;
    LiquifyState *q = &ed->liquify;
    px_liquify_reset(q->field);
    memcpy(q->preview->data, q->source->data, px_raster_bytes(q->source));
    return true;
}

const PxRaster *edit_liquify_preview(const Editor *ed) { return ed->liquify.active ? ed->liquify.preview : NULL; }

PxRect edit_liquify_area(const Editor *ed) { return ed->liquify.active ? ed->liquify.area : px_rect(0, 0, 0, 0); }

bool edit_liquify_end(Editor *ed, bool commit) {
    Session *s = current(ed);
    if (!s) return false;
    LiquifyState *q = &ed->liquify;
    if (!commit || px_liquify_is_identity(q->field)) {
        drop(q);
        return !commit;
    }
    PxDocument *d = s->doc;
    const int index = q->layer;
    editor_flush_pending(ed);
    if (!px_doc_prepare_layer_edit(d, index)) { /* bloqueio mudou enquanto a janela estava aberta */
        drop(q);
        editor_status(ed, "A camada não aceita pixels agora.");
        return false;
    }
    PxLayer *l = &d->layers[index];
    PxRect dirty = px_rect(0, 0, 0, 0);
    for (int y = 0; y < q->area.h; ++y)
        for (int x = 0; x < q->area.w; ++x) {
            const int lx = q->area.x + x - l->x, ly = q->area.y + y - l->y;
            if (lx < 0 || ly < 0 || lx >= l->pixels->width || ly >= l->pixels->height) continue;
            const uint8_t *from = px_raster_at(q->preview, x, y);
            uint8_t *to = px_raster_at(l->pixels, lx, ly);
            const float w = px_doc_selection_weight(d, q->area.x + x, q->area.y + y);
            if (w <= 0.0f || !memcmp(from, to, 4)) continue;
            if (w >= 1.0f) memcpy(to, from, 4);
            else
                for (int c = 0; c < 4; ++c) to[c] = (uint8_t)((float)to[c] + ((float)from[c] - (float)to[c]) * w + 0.5f);
            const PxRect one = px_rect(q->area.x + x, q->area.y + y, 1, 1);
            dirty = px_rect_is_empty(dirty) ? one : px_rect_union(dirty, one);
        }
    drop(q);
    if (px_rect_is_empty(dirty)) return false;
    session_commit_area(s, "Liquefazer", dirty);
    return true;
}
