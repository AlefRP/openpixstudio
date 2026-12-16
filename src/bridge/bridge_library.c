/*
 * bridge_library.c — ABI da leva 3b (especificacao/19): origem do pincel do
 * histórico e as bibliotecas de pontas amostradas e de padrões, com os arquivos
 * PNG delas (io/px_library.h). A interface decide onde os arquivos ficam.
 *
 *   qx_history_source  índice do estado de origem do pincel do histórico; 1 se aceitou
 *   qx_define_tip      ponta da imagem visível na seleção; número da ponta (1..) ou 0
 *   qx_tip_load        PNG → ponta nova; número ou 0
 *   qx_tip_save        ponta `number` → PNG; 1 se gravou
 *   qx_tip_remove      1 se removeu (pincéis que a usavam voltam à ponta redonda)
 *   qx_tip_preview     ponta centrada num quadrado side × side em tons de cinza (255 = tinta)
 *   qx_define_pattern  padrão do retângulo da seleção; índice ou -1
 *   qx_pattern_load/save/remove/preview  como as das pontas; a prévia é RGBA
 *   qx_swatches_read   .aco/.ase → até max cores (rgb: max × 3) e nomes (max × name_size,
 *                      cada um terminado em zero); quantas leu, ou -1 com o motivo no status
 *   qx_swatches_write  count cores e nomes separados por '\n' (NULL = sem nomes); format
 *                      0 = .aco, 1 = .ase; 1 se gravou
 */
#include "bridge_internal.h"
#include "io/px_file.h"
#include "io/px_library.h"
#include "io/px_swatch.h"

#include <stdlib.h>
#include <string.h>

#define PREVIEW_MAX 512

static bool busy(const Bridge *b) { return b->ed.modal || b->ed.dragging; }

QX_API(int, qx_history_source, (Bridge *b, int index)) {
    return !busy(b) && editor_set_history_source(&b->ed, index);
}

/* ---- pontas ---- */

QX_API(int, qx_define_tip, (Bridge *b)) { return busy(b) ? 0 : editor_define_tip(&b->ed); }

QX_API(int, qx_tip_load, (Bridge *b, const char *path)) {
    char err[256] = "";
    PxMask *tip = px_tip_load(path, err, sizeof err);
    if (!tip) {
        editor_status(&b->ed, "%s", err);
        return 0;
    }
    int number = editor_tip_add(&b->ed, tip);
    px_mask_release(tip);
    return number;
}

QX_API(int, qx_tip_save, (Bridge *b, int number, const char *path)) {
    if (number < 1 || number > b->ed.tip_count || !path) return 0;
    char err[256] = "";
    if (px_tip_save(b->ed.tips[number - 1], path, err, sizeof err)) return 1;
    editor_status(&b->ed, "%s", err);
    return 0;
}

QX_API(int, qx_tip_remove, (Bridge *b, int number)) { return !busy(b) && editor_tip_remove(&b->ed, number); }

/* Canto e escala da imagem w × h reduzida para caber, centrada, num quadrado de `side`. */
static void fit(int w, int h, int side, int *ox, int *oy, int *fw, int *fh) {
    float k = (float)side / (float)px_maxi(w, h);
    if (k > 1.0f) k = 1.0f;
    *fw = px_maxi(1, (int)((float)w * k));
    *fh = px_maxi(1, (int)((float)h * k));
    *ox = (side - *fw) / 2;
    *oy = (side - *fh) / 2;
}

QX_API(int, qx_tip_preview, (Bridge *b, int number, int side, unsigned char *out, size_t size)) {
    if (number < 1 || number > b->ed.tip_count || side < 1 || side > PREVIEW_MAX || !out ||
        size < (size_t)side * (size_t)side)
        return 0;
    const PxMask *tip = b->ed.tips[number - 1];
    int ox, oy, fw, fh;
    fit(tip->width, tip->height, side, &ox, &oy, &fw, &fh);
    memset(out, 0, (size_t)side * (size_t)side);
    for (int y = 0; y < fh; ++y)
        for (int x = 0; x < fw; ++x)
            out[(size_t)(y + oy) * (size_t)side + (size_t)(x + ox)] =
                px_mask_get(tip, (int)((int64_t)x * tip->width / fw), (int)((int64_t)y * tip->height / fh));
    return 1;
}

/* ---- padrões ---- */

QX_API(int, qx_define_pattern, (Bridge *b, const char *name)) {
    return busy(b) ? -1 : editor_define_pattern(&b->ed, name);
}

QX_API(int, qx_pattern_load, (Bridge *b, const char *path, const char *name)) {
    char err[256] = "";
    PxRaster *pattern = px_pattern_load(path, err, sizeof err);
    if (!pattern) {
        editor_status(&b->ed, "%s", err);
        return -1;
    }
    int index = editor_pattern_add(&b->ed, pattern, name);
    px_raster_release(pattern);
    return index;
}

QX_API(int, qx_pattern_save, (Bridge *b, int index, const char *path)) {
    if (index < 0 || index >= b->ed.pattern_count || !path) return 0;
    char err[256] = "";
    if (px_pattern_save(b->ed.patterns[index], path, err, sizeof err)) return 1;
    editor_status(&b->ed, "%s", err);
    return 0;
}

QX_API(int, qx_pattern_remove, (Bridge *b, int index)) { return !busy(b) && editor_pattern_remove(&b->ed, index); }

QX_API(int, qx_pattern_preview, (Bridge *b, int index, int side, unsigned char *out, size_t size)) {
    if (index < 0 || index >= b->ed.pattern_count || side < 1 || side > PREVIEW_MAX || !out ||
        size < (size_t)side * (size_t)side * 4)
        return 0;
    const PxRaster *p = b->ed.patterns[index];
    if (px_maxi(p->width, p->height) <= side) {
        /* cabe: repete até encher o quadrado, mostrando como ladrilha */
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x)
                memcpy(out + ((size_t)y * (size_t)side + (size_t)x) * 4, px_raster_at(p, x % p->width, y % p->height), 4);
        return 1;
    }
    int ox, oy, fw, fh;
    fit(p->width, p->height, side, &ox, &oy, &fw, &fh);
    memset(out, 0, (size_t)side * (size_t)side * 4);
    for (int y = 0; y < fh; ++y)
        for (int x = 0; x < fw; ++x)
            memcpy(out + ((size_t)(y + oy) * (size_t)side + (size_t)(x + ox)) * 4,
                   px_raster_at(p, (int)((int64_t)x * p->width / fw), (int)((int64_t)y * p->height / fh)), 4);
    return 1;
}

/* ---------------------------------------------------------------------------
 * Amostras de cor (.aco e .ase)
 * ------------------------------------------------------------------------- */

QX_API(int, qx_swatches_read,
       (Bridge *b, const char *path, unsigned char *rgb, char *names, int max, int name_size)) {
    if (!path || !rgb || max < 0 || max > PX_SWATCH_MAX || (names && name_size < 1)) return -1;
    char err[256] = "";
    int count = 0;
    PxSwatch *list = px_swatches_load(path, &count, err, sizeof err);
    if (!list) {
        editor_status(&b->ed, "%s", err);
        return -1;
    }
    int n = count < max ? count : max;
    for (int i = 0; i < n; ++i) {
        memcpy(rgb + (size_t)i * 3, list[i].rgb, 3);
        if (names) {
            char *slot = names + (size_t)i * (size_t)name_size;
            size_t length = strlen(list[i].name);
            if (length >= (size_t)name_size) length = (size_t)name_size - 1; /* name_size ≥ PX_SWATCH_NAME evita cortes */
            memcpy(slot, list[i].name, length);
            slot[length] = '\0';
        }
    }
    free(list);
    if (count) editor_status(&b->ed, "%d amostras lidas de \"%s\".", count, px_path_basename(path));
    else editor_status(&b->ed, "\"%s\" não tem cores que o OpenPix Studio converta.", px_path_basename(path));
    return n;
}

QX_API(int, qx_swatches_write,
       (Bridge *b, const char *path, int format, int count, const unsigned char *rgb, const char *names)) {
    if (!path || count < 0 || count > PX_SWATCH_MAX || (count && !rgb) || format < 0 ||
        format >= PX_SWATCH_FORMAT_COUNT)
        return 0;
    PxSwatch *list = px_realloc(NULL, (size_t)(count ? count : 1) * sizeof *list);
    memset(list, 0, (size_t)(count ? count : 1) * sizeof *list);
    const char *cursor = names;
    for (int i = 0; i < count; ++i) {
        memcpy(list[i].rgb, rgb + (size_t)i * 3, 3);
        if (!cursor) continue;
        const char *end = strchr(cursor, '\n');
        size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
        size_t copy = length < PX_SWATCH_NAME - 1 ? length : PX_SWATCH_NAME - 1;
        while (copy > 0 && ((unsigned char)cursor[copy] & 0xC0) == 0x80 && copy < length) --copy; /* sem cortar UTF-8 */
        memcpy(list[i].name, cursor, copy);
        cursor = end ? end + 1 : NULL;
    }
    char err[256] = "";
    bool ok = px_swatches_save(path, list, count, (PxSwatchFormat)format, err, sizeof err);
    if (ok) editor_status(&b->ed, "%d amostras gravadas em \"%s\".", count, px_path_basename(path));
    else editor_status(&b->ed, "%s", err);
    free(list);
    return ok;
}
