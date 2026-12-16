#include "editor/edit_shape.h"

#include <math.h>
#include <string.h>

#include "core/px_composite.h"
#include "core/px_fill.h"
#include "core/px_transform.h"

/* Sessão livre para mudar a estrutura de camadas; NULL com o motivo na barra de status. */
static Session *ready(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return NULL;
    if (ed->dragging || ed->preview.active || ed->liquify.active) {
        editor_status(ed, "Conclua a operação atual antes de alterar as camadas.");
        return NULL;
    }
    return s;
}

PxPath *edit_shape_build(EdShapeKind kind, const float *v, int count) {
    if (!v || count < 0) return NULL;
    for (int i = 0; i < count; ++i)
        if (!isfinite(v[i])) return NULL;
    switch (kind) {
    case ED_SHAPE_RECT: return count == 5 ? px_path_rect(v[0], v[1], v[2], v[3], v[4]) : NULL;
    case ED_SHAPE_ELLIPSE: return count == 4 ? px_path_ellipse(v[0], v[1], v[2], v[3]) : NULL;
    case ED_SHAPE_POLYGON:
        if (count != 6 || v[3] != floorf(v[3]) || v[3] < 3.0f || v[3] > 100.0f) return NULL;
        return px_path_polygon(v[0], v[1], v[2], (int)v[3], v[4], v[5]);
    case ED_SHAPE_LINE: return count == 5 ? px_path_line(v[0], v[1], v[2], v[3], v[4]) : NULL;
    case ED_SHAPE_PATH: return px_path_decode(v, (size_t)count);
    default: return NULL;
    }
}

static int add_shape(Editor *ed, Session *s, const PxPath *path, const float color[4], const char *name) {
    if (!s || !path) return -1;
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_SOLID, ed->ts.fg, ed->ts.bg);
    if (color) {
        for (int i = 0; i < 4; ++i)
            if (!isfinite(color[i]) || color[i] < 0.0f || color[i] > 1.0f) {
                px_fill_spec_clear(&spec);
                editor_status(ed, "Cor inválida para a forma.");
                return -1;
            }
        memcpy(spec.color, color, sizeof spec.color);
    }
    editor_flush_pending(ed);
    PxDocument *d = s->doc;
    const int index = px_doc_add_shape_layer(d, &spec, path, name && *name ? name : "Forma");
    px_fill_spec_clear(&spec);
    if (index < 0) {
        editor_status(ed, "A forma não cabe no documento.");
        return -1;
    }
    if (px_doc_layer_locked(d, index)) { /* entrou num grupo bloqueado */
        px_doc_delete_layer(d, index);
        editor_status(ed, "O grupo está bloqueado.");
        return -1;
    }
    ed->last_paint_valid = false;
    session_commit(s, "Nova forma");
    return index;
}

int edit_shape_add(Editor *ed, const PxPath *path, const float color[4], const char *name) {
    return add_shape(ed, ready(ed), path, color, name);
}

int edit_shape_add_from_tool(Editor *ed, const PxPath *path, const float color[4], const char *name) {
    return add_shape(ed, editor_session(ed), path, color, name);
}

static bool set_path(Editor *ed, int index, const PxPath *path, const char *label) {
    Session *s = ready(ed);
    if (!s || !path) return false;
    PxDocument *d = s->doc;
    if (index < 0 || index >= d->layer_count || !d->layers[index].path) {
        editor_status(ed, "A camada escolhida não é uma camada de forma.");
        return false;
    }
    if (px_doc_layer_locked(d, index)) {
        editor_status(ed, "A camada \"%s\" está bloqueada.", d->layers[index].name);
        return false;
    }
    PxPath *current = px_doc_shape_path(d, index);
    const bool same = px_path_equal(current, path);
    px_path_release(current);
    if (same) return false;
    editor_flush_pending(ed);
    if (!px_doc_set_shape_path(d, index, path)) {
        editor_status(ed, "A forma não cabe no documento.");
        return false;
    }
    session_commit(s, label);
    return true;
}

bool edit_shape_set_path(Editor *ed, int index, const PxPath *path) {
    return set_path(ed, index, path, "Editar forma");
}

/* ---------------------------------------------------------------------------
 * Transformação livre: a caixa do caminho vai para quatro cantos
 * ------------------------------------------------------------------------- */

static const char *quad_path(Editor *ed, const double quad[8], PxPath **out) {
    *out = NULL;
    Session *s = editor_session(ed);
    if (!s) return "Abra um documento antes de transformar uma forma.";
    if (ed->dragging || ed->preview.active || ed->liquify.active)
        return "Conclua a operação atual antes de transformar a forma.";
    PxDocument *d = s->doc;
    if (!px_doc_active_layer(d)->path) return "A camada ativa não é uma camada de forma.";
    if (px_doc_layer_locked(d, d->active)) return "Desbloqueie a camada antes de transformá-la.";
    if (!quad) return "Os cantos precisam formar um quadrilátero convexo, sem lados cruzados.";
    PxQuad q;
    for (int i = 0; i < 4; ++i) {
        q.x[i] = quad[i * 2];
        q.y[i] = quad[i * 2 + 1];
    }
    PxRect area;
    double h[9];
    if (px_quad_bounds(&q, &area) != PX_TRANSFORM_OK || !px_quad_homography(&q, h))
        return "Os cantos precisam formar um quadrilátero convexo, sem lados cruzados.";
    PxPath *path = px_doc_shape_path(d, d->active);
    float b[4];
    const bool bounded = px_path_bounds(path, b) && b[2] > b[0] && b[3] > b[1];
    const double xs[4] = {b[0], b[2], b[2], b[0]}, ys[4] = {b[1], b[1], b[3], b[3]};
    bool identity = bounded;
    for (int i = 0; i < 4 && identity; ++i) identity = q.x[i] == xs[i] && q.y[i] == ys[i];
    if (identity) {
        *out = px_path_retain(path); /* os cantos da própria caixa: sem arredondamento */
    } else if (bounded) {
        /* M = H · N, com N levando a caixa do caminho ao quadrado unitário */
        const double w = (double)b[2] - b[0], hh = (double)b[3] - b[1];
        const double n[9] = {1.0 / w, 0, -b[0] / w, 0, 1.0 / hh, -b[1] / hh, 0, 0, 1};
        double m[9];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                m[r * 3 + c] = h[r * 3] * n[c] + h[r * 3 + 1] * n[3 + c] + h[r * 3 + 2] * n[6 + c];
        *out = px_path_projected(path, m);
    }
    px_path_release(path);
    if (!bounded) return "A forma não tem largura e altura para transformar.";
    return *out ? NULL : "A forma transformada sai da área permitida.";
}

bool edit_shape_transform_quad(Editor *ed, const double quad[8]) {
    PxPath *path;
    const char *error = quad_path(ed, quad, &path);
    if (error) {
        editor_message(ed, "%s", error);
        return false;
    }
    PxDocument *d = editor_session(ed)->doc;
    PxPath *current = px_doc_shape_path(d, d->active);
    const bool same = px_path_equal(current, path); /* os mesmos cantos: nada a gravar */
    px_path_release(current);
    const bool ok = same || set_path(ed, d->active, path, "Transformar forma");
    px_path_release(path);
    return ok;
}

PxRaster *edit_shape_transform_quad_preview(Editor *ed, const double quad[8]) {
    PxPath *path;
    if (quad_path(ed, quad, &path)) return NULL; /* prévia inválida é silenciosa durante o arraste */
    PxDocument *copy = px_doc_snapshot(editor_session(ed)->doc);
    const bool ok = px_doc_set_shape_path(copy, copy->active, path);
    px_path_release(path);
    PxRaster *composite = ok ? px_composite(copy) : NULL;
    px_doc_free(copy);
    return composite;
}
