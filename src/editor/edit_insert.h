/*
 * edit_insert.h - copy an external straight-alpha RGBA8 buffer into a new layer.
 *
 * data/name are borrowed for this call only; the document owns its pixel copy.
 * stride may include row padding. length must cover every pixel through the end
 * of the last row; padding after the last row is optional. A truthful buffer
 * extent and a valid UTF-8, NUL-terminated name (or NULL) are caller contracts.
 *
 * A successful insertion activates a new layer immediately above the old active
 * layer and records one history state. It does not modify the old layer, depend
 * on its lock, or apply the selection to the supplied pixels. Returns false with
 * a host message on validation/allocation failure, without changing the document.
 */
#ifndef PX_EDIT_INSERT_H
#define PX_EDIT_INSERT_H

#include "editor/editor.h"
#include "editor/edit_limits.h"

bool edit_insert_rgba(Editor *ed, const uint8_t *data, size_t length, size_t stride,
                      int width, int height, int x, int y, const char *name);

/*
 * The same buffer contract, for other operations that take borrowed pixels (the
 * clipboard). edit_rgba_check returns NULL when the extent is valid, or the
 * message to show; edit_rgba_copy then returns an owned raster, or NULL when
 * memory is insufficient. Neither touches the editor.
 */
const char *edit_rgba_check(const uint8_t *data, size_t length, size_t stride, int width, int height);
PxRaster *edit_rgba_copy(const uint8_t *data, size_t stride, int width, int height);

#endif
