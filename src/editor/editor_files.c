/* editor_files.c — novo, abrir, salvar e exportar. */
#include "editor/editor.h"
#include "core/px_composite.h"
#include "editor/edit_insert.h"
#include "editor/edit_smart.h"
#include "io/px_image.h"
#include "io/px_io.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PPI_MIN 1.0f
#define PPI_MAX 10000.0f

void editor_new_document(Editor *ed, int width, int height, PxColor8 background, float ppi) {
    editor_new_document_named(ed, width, height, background, ppi > 0.0f ? ppi : 72.0f, NULL);
}

/* Nome digitado: sem espaços nas pontas e sem caracteres de controle; cabe em Session.name. */
static void clean_name(const char *name, char *out, size_t size) {
    char trimmed[SESSION_NAME_MAX];
    px_strlcpy(trimmed, name ? name : "", sizeof trimmed); /* corta sem partir um caractere UTF-8 */
    for (char *c = trimmed; *c; ++c)
        if ((unsigned char)*c < 0x20 || *c == 0x7f) *c = ' ';
    const char *start = trimmed;
    while (*start == ' ') start++;
    size_t length = strlen(start);
    while (length > 0 && start[length - 1] == ' ') length--;
    if (length >= size) length = size - 1;
    memcpy(out, start, length);
    out[length] = '\0';
}

bool editor_new_document_named(Editor *ed, int width, int height, PxColor8 background, float ppi, const char *name) {
    if (width < 1 || height < 1 || width > PX_MAX_DIM || height > PX_MAX_DIM || !isfinite(ppi) || ppi < PPI_MIN ||
        ppi > PPI_MAX)
        return false;
    char title[SESSION_NAME_MAX];
    clean_name(name, title, sizeof title);
    if (!title[0]) snprintf(title, sizeof title, "Sem título-%d", ++ed->untitled_count);
    PxDocument *d = px_doc_new(width, height, background);
    d->ppi = ppi;
    editor_add_session(ed, d, NULL, title, "Novo");
    return true;
}

/* O caminho precisa caber em Session.path: truncado, "Salvar" gravaria em outro arquivo. */
static bool path_fits(Editor *ed, const char *path) {
    if (path && path[0] && strlen(path) < SESSION_PATH_MAX) return true;
    editor_message(ed, "O caminho do arquivo está vazio ou é longo demais (máximo de %d bytes).", SESSION_PATH_MAX - 1);
    return false;
}

bool editor_open_path(Editor *ed, const char *path) {
    if (!path_fits(ed, path)) return false;
    for (int i = 0; i < ed->session_count; ++i) {
        if (ed->sessions[i]->path[0] && strcmp(ed->sessions[i]->path, path) == 0) {
            editor_activate(ed, i); /* já aberto */
            return true;
        }
    }
    char err[256] = "", note[512] = "";
    PxDocument *d = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    if (!d) {
        editor_message(ed, "Não foi possível abrir \"%s\".\n\n%s", px_path_basename(path), err);
        return false;
    }
    bool project = px_path_has_ext(path, PX_PROJECT_EXT); /* .phx antigo: salvar pede um .opx novo */
    editor_add_session(ed, d, project ? path : NULL, px_path_basename(path), "Abrir");
    editor_status(ed,
                  d->layer_count == 1 ? "Aberto: %s (%d × %d px, %d camada)%s%s"
                                      : "Aberto: %s (%d × %d px, %d camadas)%s%s",
                  px_path_basename(path), d->width, d->height, d->layer_count, note[0] ? " — " : "", note);
    return true;
}

void editor_open_dialog(Editor *ed) {
    char path[SESSION_PATH_MAX];
    if (editor_host_choose_file(ed, ED_FILE_OPEN, NULL, path, sizeof path)) editor_open_path(ed, path);
}

/* Nome do documento com a extensão trocada (sugestão para "Salvar como"). */
static void suggest_name(const Session *s, const char *ext, char *out, size_t size) {
    char base[SESSION_NAME_MAX];
    px_strlcpy(base, s->name, sizeof base);
    char *dot = strrchr(base, '.');
    if (dot && dot != base) *dot = '\0';
    snprintf(out, size, "%s%s", base, ext);
}

static void ensure_extension(char *path, size_t size, const char *ext) {
    if (!px_path_has_ext(path, ext) && strlen(path) + strlen(ext) < size) strcat(path, ext);
}

bool editor_save_path(Editor *ed, const char *path) {
    Session *s = editor_session(ed);
    if (!s || !path_fits(ed, path)) return false;
    char target[SESSION_PATH_MAX]; /* cópia: `path` pode ser o próprio s->path */
    px_strlcpy(target, path, sizeof target);
    char err[256] = "";
    if (!px_opx_save(s->doc, target, err, sizeof err)) {
        editor_message(ed, "Não foi possível salvar \"%s\".\n\n%s", px_path_basename(target), err);
        return false;
    }
    session_mark_saved(s, target);
    px_strlcpy(s->name, px_path_basename(target), sizeof s->name);
    editor_status(ed, "Salvo: %s", s->name);
    return true;
}

bool editor_save_copy_path(Editor *ed, const char *path) {
    Session *s = editor_session(ed);
    if (!s || !path_fits(ed, path)) return false;
    char err[256] = "";
    if (!px_opx_save(s->doc, path, err, sizeof err)) {
        editor_message(ed, "Não foi possível salvar a cópia \"%s\".\n\n%s", px_path_basename(path), err);
        return false;
    }
    editor_status(ed, "Cópia salva: %s", px_path_basename(path));
    return true;
}

bool editor_save_recovery(Editor *ed, int index, const char *path) {
    if (index < 0 || index >= ed->session_count || !path || !path[0] || ed->dragging || ed->preview.active)
        return false;
    char err[256] = "";
    return px_opx_save(ed->sessions[index]->doc, path, err, sizeof err);
}

bool editor_open_recovery(Editor *ed, const char *recovery_path, const char *original_path, const char *name) {
    if (!recovery_path || !recovery_path[0]) return false;
    char err[256] = "";
    PxDocument *d = px_opx_load(recovery_path, err, sizeof err);
    if (!d) {
        editor_status(ed, "Não foi possível recuperar \"%s\": %s", name && name[0] ? name : px_path_basename(recovery_path),
                      err);
        return false;
    }
    char title[SESSION_NAME_MAX];
    clean_name(name, title, sizeof title);
    if (!title[0]) snprintf(title, sizeof title, "Recuperado-%d", ++ed->untitled_count);
    bool keep_path = original_path && original_path[0] && strlen(original_path) < SESSION_PATH_MAX &&
                     px_path_has_ext(original_path, PX_PROJECT_EXT);
    editor_add_session(ed, d, keep_path ? original_path : NULL, title, "Recuperar");
    Session *s = editor_session(ed);
    if (s) s->saved_serial = 0; /* seriais começam em 1: fica alterado até ser salvo */
    editor_status(ed, "Recuperado: %s", title);
    return true;
}

bool editor_save(Editor *ed, bool save_as) {
    Session *s = editor_session(ed);
    if (!s) return false;
    if (!save_as && s->path[0]) return editor_save_path(ed, s->path);
    char path[SESSION_PATH_MAX], suggested[SESSION_NAME_MAX + 8];
    suggest_name(s, PX_PROJECT_EXT, suggested, sizeof suggested);
    if (!editor_host_choose_file(ed, ED_FILE_SAVE_PROJECT, suggested, path, sizeof path)) return false;
    ensure_extension(path, sizeof path, PX_PROJECT_EXT);
    return editor_save_path(ed, path);
}

bool editor_export_path(Editor *ed, const char *path) {
    Session *s = editor_session(ed);
    if (!s || !path_fits(ed, path)) return false;
    char err[256] = "", note[512] = "";
    const int format = px_image_format_for_path(path);
    if (format < 0) {
        editor_message(ed,
                       "Não foi possível exportar \"%s\".\n\nUse .png, .jpg, .bmp, .tga, .tif, .psd, .pcx, .wbmp, "
                       ".pnm/.pbm/.pgm/.ppm/.pam/.pfm, .hdr/.pic, .pxr, .cin ou .dpx.",
                       px_path_basename(path));
        return false;
    }
    PxExportOptions o = px_export_defaults((PxImageFormat)format);
    o.quality = px_clampi(ed->prefs.jpeg_quality, 1, 100);
    if (!px_image_export_noted(s->doc, path, &o, note, sizeof note, err, sizeof err)) {
        editor_message(ed, "Não foi possível exportar \"%s\".\n\n%s", px_path_basename(path), err);
        return false;
    }
    editor_status(ed, "Exportado: %s%s%s", px_path_basename(path), note[0] ? " — " : "", note);
    return true;
}

bool editor_export_with(Editor *ed, const char *path, const PxExportOptions *options) {
    Session *s = editor_session(ed);
    if (!s || !path_fits(ed, path)) return false;
    if (!px_export_options_valid(options)) {
        editor_message(ed, "Opções de exportação inválidas: tamanho entre 1 e %d px e qualidade entre 1 e 100.",
                       PX_MAX_DIM);
        return false;
    }
    if (px_image_format_for_path(path) != (int)options->format) {
        editor_message(ed, "A extensão de \"%s\" não corresponde ao formato escolhido.", px_path_basename(path));
        return false;
    }
    char err[256] = "", note[512] = "";
    if (!px_image_export_noted(s->doc, path, options, note, sizeof note, err, sizeof err)) {
        editor_message(ed, "Não foi possível exportar \"%s\".\n\n%s", px_path_basename(path), err);
        return false;
    }
    if (options->format == PX_FORMAT_JPEG) ed->prefs.jpeg_quality = options->quality;
    const int w = options->width ? options->width : s->doc->width;
    const int h = options->height ? options->height : s->doc->height;
    editor_status(ed, "Exportado: %s (%d × %d px)%s%s", px_path_basename(path), w, h, note[0] ? " — " : "", note);
    return true;
}

bool editor_export_estimate(const Editor *ed, const PxExportOptions *options, double *bytes) {
    const Session *s = editor_session(ed);
    if (bytes) *bytes = 0.0;
    return s && px_image_estimate(s->doc, options, bytes);
}

void editor_export(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return;
    char suggested[SESSION_NAME_MAX + 8], path[SESSION_PATH_MAX];
    suggest_name(s, ".png", suggested, sizeof suggested);
    if (!editor_host_choose_file(ed, ED_FILE_EXPORT, suggested, path, sizeof path)) return;
    if (!px_image_is_export_path(path)) ensure_extension(path, sizeof path, ".png");
    editor_export_path(ed, path);
}

bool editor_lut_load(Editor *ed, const char *path) {
    if (!path || !path[0]) return false;
    char err[256] = "";
    PxLut *lut = px_lut_load(path, err, sizeof err);
    if (!lut) {
        editor_message(ed, "Não foi possível carregar \"%s\".\n\n%s", px_path_basename(path), err);
        return false;
    }
    px_lut_release(ed->lut);
    ed->lut = lut;
    editor_status(ed, "Tabela carregada: %s (%s %d)", lut->title[0] ? lut->title : px_path_basename(path),
                  lut->is_3d ? "3D" : "1D", lut->size);
    return true;
}

void editor_lut_clear(Editor *ed) {
    px_lut_release(ed->lut);
    ed->lut = NULL;
}

bool editor_smart_replace_path(Editor *ed, const char *path) {
    Session *s = editor_session(ed);
    if (!s || !px_doc_active_layer(s->doc)->smart) {
        editor_message(ed, "Escolha um objeto inteligente para substituir o conteúdo.");
        return false;
    }
    if (!path_fits(ed, path)) return false;
    char err[256] = "", note[512] = "";
    PxDocument *source = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    if (!source) {
        editor_message(ed, "Não foi possível abrir \"%s\".\n\n%s", px_path_basename(path), err);
        return false;
    }
    PxRaster *flat = px_composite(source);
    px_doc_free(source);
    if (!flat) {
        editor_message(ed, "Não há memória suficiente para abrir \"%s\".", px_path_basename(path));
        return false;
    }
    const bool ok = edit_smart_replace(ed, flat, "Substituir conteúdo");
    if (ok)
        editor_status(ed, "Conteúdo substituído: %s (%d × %d px)%s%s", px_path_basename(path), flat->width, flat->height,
                      note[0] ? " — " : "", note);
    px_raster_release(flat);
    return ok;
}

bool editor_smart_export_path(Editor *ed, const char *path) {
    PxRaster *content = edit_smart_content(ed);
    if (!content) {
        editor_message(ed, "Escolha um objeto inteligente para exportar o conteúdo.");
        return false;
    }
    if (!path_fits(ed, path)) {
        px_raster_release(content);
        return false;
    }
    if (!px_image_is_export_path(path)) {
        editor_message(ed,
                       "Use PNG, JPEG, TIFF, BMP, TGA, PSD, PCX, WBMP, PNM/PAM/PFM, Radiance HDR, Pixar ou "
                       "Cineon/DPX para exportar o conteúdo.");
        px_raster_release(content);
        return false;
    }
    PxDocument *doc = px_doc_from_raster(content, "Conteúdo"); /* assume a referência */
    char err[256] = "";
    const bool ok = px_image_export(doc, path, 92, err, sizeof err);
    if (ok) editor_status(ed, "Conteúdo exportado: %s (%d × %d px)", px_path_basename(path), doc->width, doc->height);
    else editor_message(ed, "Não foi possível exportar \"%s\".\n\n%s", px_path_basename(path), err);
    px_doc_free(doc);
    return ok;
}

bool editor_place_path(Editor *ed, const char *path, int x, int y, bool center) {
    Session *s = editor_session(ed);
    if (!s) {
        editor_message(ed, "Abra um documento antes de colocar uma imagem.");
        return false;
    }
    if (!path_fits(ed, path)) return false;
    char err[256] = "", note[512] = "";
    PxDocument *source = px_io_open_noted(path, err, sizeof err, note, sizeof note);
    if (!source) {
        editor_message(ed, "Não foi possível abrir \"%s\".\n\n%s", px_path_basename(path), err);
        return false;
    }
    PxRaster *flat = px_composite(source);
    px_doc_free(source);
    if (!flat) {
        editor_message(ed, "Não há memória suficiente para colocar \"%s\".", px_path_basename(path));
        return false;
    }
    if (center) {
        x = (s->doc->width - flat->width) / 2;
        y = (s->doc->height - flat->height) / 2;
    }
    char name[SESSION_NAME_MAX];
    clean_name(px_path_basename(path), name, sizeof name);
    char *dot = strrchr(name, '.');
    if (dot && dot != name) *dot = '\0';
    size_t row = (size_t)flat->width * 4u;
    bool ok = edit_insert_rgba(ed, flat->data, row * (size_t)flat->height, row, flat->width, flat->height, x, y, name);
    if (ok)
        editor_status(ed, "Colocado: %s (%d × %d px)%s%s", px_path_basename(path), flat->width, flat->height,
                      note[0] ? " — " : "", note);
    px_raster_release(flat);
    return ok;
}
