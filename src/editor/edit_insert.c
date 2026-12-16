#include "editor/edit_insert.h"

#include <stdlib.h>
#include <string.h>

static bool fail(Editor *ed, const char *message) {
    editor_message(ed, "%s", message);
    return false;
}

const char *edit_rgba_check(const uint8_t *data, size_t length, size_t stride, int width, int height) {
    if (!data || width < 1 || height < 1 || width > PX_MAX_DIM || height > PX_MAX_DIM)
        return "O buffer da camada deve ter dimensões válidas de até 20000 pixels por lado.";
    size_t row_bytes = (size_t)width * 4u;
    size_t previous_rows = (size_t)height - 1u;
    if (stride < row_bytes || previous_rows > (SIZE_MAX - row_bytes) / stride ||
        previous_rows * stride + row_bytes > length || row_bytes > SIZE_MAX / (size_t)height)
        return "O buffer RGBA está incompleto ou seu espaçamento de linhas é inválido.";
    return NULL;
}

PxRaster *edit_rgba_copy(const uint8_t *data, size_t stride, int width, int height) {
    size_t row_bytes = (size_t)width * 4u;
    PxRaster *pixels = calloc(1, sizeof *pixels);
    if (!pixels) return NULL;
    pixels->width = width;
    pixels->height = height;
    pixels->refcount = 1;
    pixels->data = malloc(row_bytes * (size_t)height);
    if (!pixels->data) {
        free(pixels);
        return NULL;
    }
    for (int row = 0; row < height; ++row)
        memcpy(pixels->data + (size_t)row * row_bytes, data + (size_t)row * stride, row_bytes);
    return pixels;
}

bool edit_insert_rgba(Editor *ed, const uint8_t *data, size_t length, size_t stride,
                      int width, int height, int x, int y, const char *name) {
    Session *session = editor_session(ed);
    if (!session) return fail(ed, "Abra um documento antes de inserir uma camada.");
    if (ed->dragging || ed->preview.active)
        return fail(ed, "Conclua a operação atual antes de inserir uma camada.");
    const char *problem = edit_rgba_check(data, length, stride, width, height);
    if (problem) return fail(ed, problem);
    if (x < -EDITOR_LAYER_OFFSET_LIMIT || y < -EDITOR_LAYER_OFFSET_LIMIT ||
        (int64_t)x + width > EDITOR_LAYER_OFFSET_LIMIT || (int64_t)y + height > EDITOR_LAYER_OFFSET_LIMIT)
        return fail(ed, "A posição da camada está além do limite permitido para inserção.");

    /* Copy first: borrowed buffers may alias another layer, and allocation or
     * validation must not leave a partially inserted document behind. */
    PxRaster *pixels = edit_rgba_copy(data, stride, width, height);
    if (!pixels) return fail(ed, "Não há memória suficiente para inserir a camada.");

    /* A prior continuous edit is a separate operation; only flush after the
     * external data is validated and owned by the editor. */
    editor_flush_pending(ed);
    px_doc_add_layer_with_pixels(session->doc, pixels, x, y, name && name[0] ? name : NULL);
    ed->crop.active = false;
    ed->last_paint_valid = false;
    session_commit(session, "Inserir camada");
    editor_status(ed, "Camada inserida: %d × %d px", width, height);
    return true;
}
