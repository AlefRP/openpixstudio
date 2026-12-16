#include "io/px_io.h"
#include "io/px_psd.h"
#include <stdlib.h>

PxDocument *px_io_open_noted(const char *path, char *err, size_t err_size, char *note, size_t note_size) {
    if (note && note_size) note[0] = '\0';
    if (px_path_has_ext(path, PX_PROJECT_EXT) || px_path_has_ext(path, PX_LEGACY_PROJECT_EXT) ||
        px_path_has_ext(path, PX_OLDEST_PROJECT_EXT)) {
        return px_opx_load(path, err, err_size);
    }
    if (px_psd_is_path(path)) {
        PxPsdReport report;
        PxDocument *d = px_psd_load(path, &report, err, err_size);
        if (d) px_psd_report_text(&report, false, note, note_size);
        return d;
    }
    PxColorReport color;
    PxDocument *d = px_image_load_color(path, &color, err, err_size);
    if (d) px_color_report_text(&color, note, note_size);
    return d;
}

#define CUBE_MAX_BYTES ((size_t)256 << 20) /* 128³ linhas de texto cabem com folga */

PxLut *px_lut_load(const char *path, char *err, size_t err_size) {
    size_t size = 0;
    uint8_t *data = px_read_file(path, &size);
    if (!data) {
        px_set_error(err, err_size, "Não foi possível ler o arquivo.");
        return NULL;
    }
    PxLut *lut = NULL;
    if (size > CUBE_MAX_BYTES || !px_budget_allows(size * 2u)) px_set_error(err, err_size, "O arquivo .cube é grande demais.");
    else lut = px_lut_parse((const char *)data, size, err, err_size);
    free(data);
    return lut;
}

PxDocument *px_io_open(const char *path, char *err, size_t err_size) {
    return px_io_open_noted(path, err, err_size, NULL, 0);
}
