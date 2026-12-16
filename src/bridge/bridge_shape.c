/*
 * bridge_shape.c — camadas de forma pela ABI (especificacao/26). Geometria em
 * coordenadas do documento; o caminho viaja na forma serializada de px_path.h.
 */
#include "bridge_internal.h"
#include "editor/edit_shape.h"

/* Nova camada de forma: kind = EdShapeKind, params conforme o tipo, color RGBA 0..1 ou NULL. */
QX_API(int, qx_shape_add, (Bridge *b, int kind, const float *params, int count, const float *color, const char *name)) {
    if (!params || count < 1 || count > PX_PATH_MAX_VALUES || kind < 0 || kind >= ED_SHAPE_KIND_COUNT) return -1;
    PxPath *path = edit_shape_build((EdShapeKind)kind, params, count);
    if (!path) {
        editor_status(&b->ed, "Medidas inválidas para a forma.");
        return -1;
    }
    const int index = edit_shape_add(&b->ed, path, color, name);
    px_path_release(path);
    return index;
}

/* Caminho da camada `index` em coordenadas do documento: devolve quantos valores ele
 * tem (0 se a camada não for de forma) e os escreve em out quando cabem em `cap`. */
QX_API(int, qx_layer_path, (Bridge *b, int index, float *out, int cap)) {
    Session *s = editor_session(&b->ed);
    if (!s || index < 0 || index >= s->doc->layer_count) return 0;
    PxPath *path = px_doc_shape_path(s->doc, index);
    if (!path) return 0;
    const size_t n = px_path_encoded_size(path);
    if (out && cap >= 0 && (size_t)cap >= n) px_path_encode(path, out);
    px_path_release(path);
    return (int)n;
}

/* Troca o caminho da camada de forma (forma serializada, coordenadas do documento). */
QX_API(int, qx_layer_set_path, (Bridge *b, int index, const float *values, int count)) {
    if (!values || count < 2 || count > PX_PATH_MAX_VALUES) return 0;
    PxPath *path = px_path_decode(values, (size_t)count);
    if (!path) {
        editor_status(&b->ed, "Caminho inválido.");
        return 0;
    }
    const bool ok = edit_shape_set_path(&b->ed, index, path);
    px_path_release(path);
    return ok;
}

/* Transformação livre da forma ativa: quad = 8 doubles (x, y) dos cantos superior esquerdo,
 * superior direito, inferior direito e inferior esquerdo da caixa do caminho. */
QX_API(int, qx_shape_transform, (Bridge *b, const double *quad)) {
    return !b->ed.modal && !b->ed.dragging && edit_shape_transform_quad(&b->ed, quad);
}

/* Composição com a forma transformada; vale até a próxima prévia de transformação. */
QX_API(const uint8_t *, qx_shape_transform_preview, (Bridge *b, const double *quad)) {
    px_raster_release(b->transform_preview);
    b->transform_preview = quad ? edit_shape_transform_quad_preview(&b->ed, quad) : NULL;
    return b->transform_preview ? b->transform_preview->data : NULL;
}
