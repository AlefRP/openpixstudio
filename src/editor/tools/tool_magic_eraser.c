/*
 * tool_magic_eraser.c — Borracha mágica (especificacao/19): um clique apaga as
 * cores parecidas com a clicada, como a varinha mágica seguida de Apagar.
 */
#include "editor/tools/tool_internal.h"

#include <math.h>

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    (void)state;
    if (!tool_pixels_only(ed)) return false;
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    const ToolSettings *t = &ed->ts;
    PxRaster *src = tool_sample_source(d, t->magic_all_layers);
    PxMask *region = px_similar_region(src, (int)floorf(e->x), (int)floorf(e->y), t->magic_tolerance,
                                       t->magic_contiguous);
    px_raster_release(src);
    if (!region) return false;
    PxLayer *l = px_doc_active_layer(d);
    PxRaster *pixels = px_raster_retain(l->pixels);
    PxMask *mask = px_mask_retain(l->mask);
    const int lx = l->x, ly = l->y;
    PxRect dirty;
    if (px_erase_mask(d, region, t->magic_opacity, &dirty)) {
        session_commit_area(ses, "Borracha mágica", dirty);
        px_raster_release(pixels);
        px_mask_release(mask);
    } else {
        /* nada a apagar (já transparente ou fora da seleção): a camada volta como era */
        px_layer_set_content(px_doc_active_layer(d), pixels, mask, lx, ly);
        session_invalidate_all(ses);
    }
    px_mask_release(region);
    return false;
}

const ToolOps tool_magic_eraser_ops = {.press = press};
