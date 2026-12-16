/* tool_bucket.c — Balde de tinta: preenche a área parecida com a cor da frente. */
#include "editor/tools/tool_internal.h"

#include <math.h>

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    (void)state;
    if (!editor_require_unlocked(ed)) return false;
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    PxRaster *src = tool_sample_source(d, ed->ts.bucket_all_layers);
    PxMask *region = px_similar_region(src, (int)floorf(e->x), (int)floorf(e->y), ed->ts.bucket_tolerance,
                                       ed->ts.bucket_contiguous);
    px_raster_release(src);
    if (!region) return false;
    PxRect dirty;
    if (px_fill_mask(d, region, ed->ts.fg, ed->ts.bucket_opacity, &dirty))
        session_commit_area(ses, "Balde de tinta", dirty);
    px_mask_release(region);
    return false;
}

const ToolOps tool_bucket_ops = {0, press, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
