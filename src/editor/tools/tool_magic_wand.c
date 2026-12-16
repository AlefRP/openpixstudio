/* tool_magic_wand.c — Varinha mágica: seleciona as cores parecidas com a clicada. */
#include "editor/tools/tool_internal.h"

#include <math.h>

static bool press(Editor *ed, void *state, const PointerEvent *e) {
    (void)state;
    Session *ses = editor_session(ed);
    PxDocument *d = ses->doc;
    PxRaster *src = tool_sample_source(d, ed->ts.wand_all_layers);
    PxMask *m = px_similar_region(src, (int)floorf(e->x), (int)floorf(e->y), ed->ts.wand_tolerance,
                                  ed->ts.wand_contiguous);
    px_raster_release(src);
    if (m) {
        px_doc_apply_selection(d, m, tool_selection_op(ed, e->mods));
        session_commit(ses, "Varinha mágica");
    }
    return false; /* termina no clique */
}

const ToolOps tool_magic_wand_ops = {0, press, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
