#include "px_library.h"

#include "px_file.h"
#include "px_image.h"

#include <stdlib.h>

static bool save_png(const uint8_t *pixels, int w, int h, int comp, const char *path, char *err, size_t err_size) {
    uint8_t *png = NULL;
    size_t size = 0;
    bool ok = px_png_encode(pixels, w, h, comp, &png, &size) && px_write_file_atomic(path, png, size);
    free(png);
    if (!ok) px_set_error(err, err_size, "Não foi possível gravar \"%s\".", px_path_basename(path));
    return ok;
}

/* RGBA de um PNG, com os lados conferidos; NULL com a mensagem em err. */
static uint8_t *load_png(const char *path, int *w, int *h, char *err, size_t err_size) {
    size_t size = 0;
    uint8_t *data = path ? px_read_file(path, &size) : NULL;
    if (!data) {
        px_set_error(err, err_size, "Não foi possível ler \"%s\".", path ? px_path_basename(path) : "");
        return NULL;
    }
    uint8_t *rgba = px_png_decode(data, size, 4, w, h);
    free(data);
    if (!rgba || *w < 1 || *h < 1 || *w > PX_LIBRARY_MAX_SIDE || *h > PX_LIBRARY_MAX_SIDE) {
        free(rgba);
        px_set_error(err, err_size, "\"%s\" não é um PNG de até %d px de lado.", px_path_basename(path),
                     PX_LIBRARY_MAX_SIDE);
        return NULL;
    }
    return rgba;
}

bool px_tip_save(const PxMask *tip, const char *path, char *err, size_t err_size) {
    if (!tip || !path || tip->width < 1 || tip->height < 1) return false;
    const size_t n = (size_t)tip->width * (size_t)tip->height;
    uint8_t *gray = px_malloc(n);
    for (size_t i = 0; i < n; ++i) gray[i] = (uint8_t)(255 - tip->data[i]);
    bool ok = save_png(gray, tip->width, tip->height, 1, path, err, err_size);
    free(gray);
    return ok;
}

PxMask *px_tip_load(const char *path, char *err, size_t err_size) {
    int w = 0, h = 0;
    uint8_t *rgba = load_png(path, &w, &h, err, err_size);
    if (!rgba) return NULL;
    PxMask *tip = px_mask_new(w, h);
    const size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t *p = rgba + i * 4;
        float luma = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
        tip->data[i] = px_byte((1.0f - luma) * px_unit(p[3]));
    }
    free(rgba);
    return tip;
}

bool px_pattern_save(const PxRaster *pattern, const char *path, char *err, size_t err_size) {
    if (!pattern || !path || pattern->width < 1 || pattern->height < 1) return false;
    return save_png(pattern->data, pattern->width, pattern->height, 4, path, err, err_size);
}

PxRaster *px_pattern_load(const char *path, char *err, size_t err_size) {
    int w = 0, h = 0;
    uint8_t *rgba = load_png(path, &w, &h, err, err_size);
    if (!rgba) return NULL;
    PxRaster *pattern = px_raster_from_rgba(w, h, rgba);
    free(rgba);
    return pattern;
}
