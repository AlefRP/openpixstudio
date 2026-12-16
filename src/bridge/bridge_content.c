/*
 * bridge_content.c — preenchimento e escala sensíveis ao conteúdo e refinar
 * seleção pela ABI (especificacao/24). O editor valida e grava o histórico.
 */
#include "bridge_internal.h"
#include "editor/edit_content.h"
#include "editor/edit_refine.h"

QX_API(int, qx_content_fill, (Bridge *b)) { return !b->ed.dragging && edit_content_aware_fill(&b->ed); }

QX_API(int, qx_content_scale, (Bridge *b, int width, int height, int protect_selection)) {
    return !b->ed.dragging && edit_content_aware_scale(&b->ed, width, height, protect_selection != 0);
}

/* Retângulo do conteúdo (alfa > 0) da camada, em coordenadas do documento: 1, ou 0 se vazia/inexistente. */
QX_API(int, qx_layer_content_bounds, (Bridge *b, int index, int *out)) {
    const Session *s = editor_session(&b->ed);
    if (!s || !out || index < 0 || index >= s->doc->layer_count) return 0;
    const PxLayer *l = &s->doc->layers[index];
    PxRect r;
    if (!l->pixels || !px_raster_content_bounds(l->pixels, &r)) return 0;
    out[0] = l->x + r.x;
    out[1] = l->y + r.y;
    out[2] = r.w;
    out[3] = r.h;
    return 1;
}

/* ---- refinar seleção: valores = raio, suavizar, difusão, contraste, deslocar ---- */

static bool refine_options(const float *v, PxRefineOptions *o) {
    if (!v) return false;
    *o = (PxRefineOptions){v[0], v[1], v[2], v[3], v[4]};
    return px_refine_valid(o);
}

QX_API(int, qx_refine_preview, (Bridge *b, const float *values, int sample_all, int view)) {
    PxRefineOptions o;
    if (b->ed.dragging || !refine_options(values, &o)) return 0;
    return edit_refine_preview(&b->ed, &o, sample_all != 0, (EditRefineView)view);
}

QX_API(int, qx_refine_end, (Bridge *b, int commit, int output)) {
    return edit_refine_end(&b->ed, commit != 0, (EditRefineOutput)output);
}

QX_API(int, qx_selection_refine, (Bridge *b, const float *values, int sample_all, int output)) {
    PxRefineOptions o;
    if (b->ed.dragging || !refine_options(values, &o)) return 0;
    return edit_selection_refine(&b->ed, &o, sample_all != 0, (EditRefineOutput)output);
}
