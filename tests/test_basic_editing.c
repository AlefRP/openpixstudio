#include "test.h"
#include "core/px_composite.h"
#include "core/px_layer_mask.h"
#include "core/px_select.h"
#include "editor/edit_arrange.h"
#include "editor/edit_fill.h"
#include "editor/edit_ops.h"
#include "editor/edit_selection.h"
#include "io/px_file.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_checks = 0, g_failures = 0;

static Session *setup(Editor *ed, int w, int h) {
    editor_init(ed, NULL);
    editor_add_session(ed, px_doc_new(w, h, px_rgba(0, 0, 0, 0)), NULL, "Test", "New");
    return editor_session(ed);
}

static void select_rect(Session *s, PxRect r) {
    PxMask *m = px_mask_new(s->doc->width, s->doc->height);
    px_mask_fill_rect(m, r);
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    session_commit(s, "Selection");
}

static void test_fill_and_stroke(void) {
    Editor ed;
    Session *s = setup(&ed, 8, 8);
    PxLayer *l = px_doc_active_layer(s->doc);
    px_layer_set_content(l, px_raster_new_filled(2, 2, px_rgba(0, 0, 255, 128)), NULL, 2, 2);
    select_rect(s, px_rect(2, 2, 1, 1));
    PxFillOptions fill = {px_rgba(255, 0, 0, 255), 0.5f, PX_BLEND_NORMAL, true, false, NULL};
    int states = s->history.count;
    CHECK(edit_fill_options(&ed, &fill));
    CHECK(s->history.count == states + 1);
    PxColor8 c = px_doc_sample(s->doc, 2, 2, false);
    CHECK(c.r == 128 && c.g == 0 && c.b == 128 && c.a == 128);
    c = px_doc_sample(s->doc, 3, 3, false);
    CHECK(c.b == 255 && c.a == 128);
    CHECK(px_doc_sample(s->doc, 0, 0, false).a == 0);
    edit_undo(&ed);
    CHECK(px_doc_active_layer(s->doc)->x == 2);
    CHECK(px_doc_sample(s->doc, 2, 2, false).r == 0);
    edit_redo(&ed);
    CHECK(px_doc_sample(s->doc, 2, 2, false).r == 128);

    l = px_doc_active_layer(s->doc);
    int group = px_doc_group_layer(s->doc, s->doc->active);
    s->doc->layers[group].locked = true;
    s->doc->active = 0;
    states = s->history.count;
    CHECK(!edit_fill_options(&ed, &fill));
    CHECK(!edit_stroke_selection(&ed, &fill, 2, PX_STROKE_INSIDE));
    CHECK(s->history.count == states);
    s->doc->layers[group].locked = false;
    fill.opacity = NAN;
    CHECK(!edit_fill_options(&ed, &fill));
    fill.opacity = 0;
    CHECK(!edit_fill_options(&ed, &fill));
    fill.opacity = 1;
    fill.mode = PX_BLEND_COUNT;
    CHECK(!edit_fill_options(&ed, &fill));
    fill.mode = PX_BLEND_NORMAL;
    CHECK(!edit_stroke_selection(&ed, &fill, NAN, PX_STROKE_INSIDE));
    CHECK(s->history.count == states);
    editor_free(&ed);

    s = setup(&ed, 9, 9);
    select_rect(s, px_rect(3, 3, 3, 3));
    fill.preserve_alpha = false;
    CHECK(edit_stroke_selection(&ed, &fill, 1, PX_STROKE_OUTSIDE));
    CHECK(px_doc_sample(s->doc, 2, 4, false).r == 255);
    CHECK(px_doc_sample(s->doc, 4, 4, false).a == 0);
    CHECK(px_mask_get(s->doc->selection, 2, 4) == 0);
    edit_undo(&ed);
    CHECK(px_doc_sample(s->doc, 2, 4, false).a == 0);
    CHECK(edit_stroke_selection(&ed, &fill, 1, PX_STROKE_INSIDE));
    CHECK(px_doc_sample(s->doc, 3, 4, false).a == 255);
    CHECK(px_doc_sample(s->doc, 4, 4, false).a == 0);
    edit_deselect(&ed);
    CHECK(!edit_stroke_selection(&ed, &fill, 1, PX_STROKE_CENTER));
    edit_select_all(&ed);
    CHECK(edit_stroke_selection(&ed, &fill, 1, PX_STROKE_INSIDE));
    CHECK(px_doc_sample(s->doc, 0, 4, false).a == 255);
    CHECK(px_doc_sample(s->doc, 4, 4, false).a == 0);
    editor_free(&ed);
}

static void test_clipboard(void) {
    Editor ed;
    Session *s = setup(&ed, 6, 6);
    const uint8_t input[] = {255,0,0,128, 0,255,0,255, 9,9,9,9, 0,0,255,64, 1,2,3,0};
    const uint8_t compact[] = {255,0,0,128, 0,255,0,255, 0,0,255,64, 1,2,3,0};
    CHECK(edit_clipboard_set(&ed, input, sizeof input, 12, 2, 2));
    CHECK(memcmp(ed.clipboard->data, compact, sizeof compact) == 0);
    uint32_t serial = ed.clip_serial;
    CHECK(!edit_clipboard_set(&ed, input, 3, 4, 1, 1));
    CHECK(!edit_clipboard_set(&ed, input, sizeof input, 3, 1, 1));
    CHECK(!edit_clipboard_set(&ed, input, SIZE_MAX, SIZE_MAX, 2, 3));
    CHECK(ed.clip_serial == serial);
    int states = s->history.count;
    ed.pending_label = "Opacity";
    edit_paste(&ed);
    CHECK(s->history.count == states + 2 && ed.pending_label == NULL);
    PxLayer *l = px_doc_active_layer(s->doc);
    CHECK(l->x == 2 && l->y == 2 && l->pixels->width == 2);
    CHECK(memcmp(l->pixels->data, compact, sizeof compact) == 0);
    edit_undo(&ed);
    CHECK(s->doc->layer_count == 1);
    edit_redo(&ed);
    select_rect(s, px_rect(2, 2, 1, 1));
    px_mask_make_unique(&s->doc->selection);
    s->doc->selection->data[2 * 6 + 2] = 128;
    session_commit(s, "Soft selection");
    edit_copy_merged(&ed);
    CHECK(ed.clipboard->width == 1 && ed.clipboard->height == 1);
    CHECK(ed.clipboard->data[0] == 255 && ed.clipboard->data[3] == 64);
    CHECK(ed.clip_x == 2 && ed.clip_y == 2 && !ed.clip_external);

    l = px_doc_active_layer(s->doc);
    l->locked = true;
    serial = ed.clip_serial;
    states = s->history.count;
    edit_copy(&ed, true);
    CHECK(ed.clip_serial == serial && s->history.count == states);
    CHECK(px_doc_sample(s->doc, 2, 2, false).a == 128);
    l->locked = false;
    edit_copy(&ed, true);
    CHECK(ed.clip_serial == serial + 1 && s->history.count == states + 1);
    CHECK(px_doc_sample(s->doc, 2, 2, false).a == 64);
    edit_undo(&ed);
    CHECK(px_doc_sample(s->doc, 2, 2, false).a == 128);

    ed.preview.active = true;
    states = s->history.count;
    serial = ed.clip_serial;
    edit_copy_merged(&ed);
    edit_paste(&ed);
    CHECK(s->history.count == states && ed.clip_serial == serial);
    ed.preview.active = false;
    editor_free(&ed);

    editor_init(&ed, NULL);
    CHECK(edit_clipboard_set(&ed, compact, sizeof compact, 8, 2, 2));
    edit_paste(&ed);
    s = editor_session(&ed);
    CHECK(s && s->doc->width == 2 && s->doc->height == 2 && s->doc->layer_count == 1);
    CHECK(memcmp(s->doc->layers[0].pixels->data, compact, sizeof compact) == 0);
    editor_free(&ed);
}

static void test_selection_colors(void) {
    PxRaster *r = px_raster_new_filled(5, 1, px_rgba(255, 0, 0, 255));
    memcpy(px_raster_at(r, 2, 0), (uint8_t[]){0,0,255,255}, 4);
    PxMask *selection = px_mask_new(5, 1);
    selection->data[0] = 255;
    PxMask *m = px_select_similar(r, selection, 0, true);
    CHECK(m->data[0] == 255 && m->data[1] == 255 && m->data[2] == 0 && m->data[3] == 0);
    px_mask_release(m);
    m = px_select_similar(r, selection, 0, false);
    CHECK(m->data[1] == 255 && m->data[2] == 0 && m->data[3] == 255);
    px_mask_release(m);
    px_raster_at(r, 4, 0)[3] = 128;
    m = px_select_color_range(r, PX_RANGE_SAMPLED, px_rgba(255,0,0,255), 0, false);
    CHECK(m->data[0] == 255 && m->data[2] == 0 && m->data[4] == 128);
    px_mask_release(m);
    m = px_select_color_range(r, PX_RANGE_SAMPLED, px_rgba(255,0,0,255), 0, true);
    CHECK(m->data[0] == 0 && m->data[2] == 255 && m->data[4] == 127);
    px_mask_release(m);
    px_mask_release(selection);
    px_raster_release(r);

    Editor ed;
    Session *s = setup(&ed, 5, 5);
    select_rect(s, px_rect(1, 1, 2, 2));
    edit_deselect(&ed);
    s->history.limit = 2;
    session_commit(s, "No selection"); /* keep only the last two empty snapshots */
    CHECK(!edit_selection_can_reselect(&ed));
    select_rect(s, px_rect(1, 1, 2, 2));
    edit_deselect(&ed);
    CHECK(edit_selection_can_reselect(&ed));
    ed.pending_label = "Pending opacity";
    CHECK(edit_selection_reselect(&ed)); /* flush evicts the sole selection owner */
    CHECK(px_mask_get(s->doc->selection, 1, 1) == 255);
    CHECK(px_mask_get(s->doc->selection, 0, 0) == 0);
    CHECK(ed.pending_label == NULL);
    CHECK(!edit_selection_can_reselect(&ed));
    editor_free(&ed);
}

static void test_arrange(void) {
    Editor ed;
    Session *s = setup(&ed, 10, 8);
    PxLayer *l = px_doc_active_layer(s->doc);
    px_layer_set_content(l, px_raster_new_filled(2, 2, px_rgba(10,20,30,255)), NULL, -2, 3);
    CHECK(px_layer_mask_add(s->doc, 0, PX_MASK_REVEAL_ALL));
    session_commit(s, "Content");
    int states = s->history.count;
    CHECK(edit_layer_align(&ed, ED_ALIGN_RIGHT));
    PxRect aligned;
    CHECK(px_raster_content_bounds(s->doc->layers[0].pixels, &aligned));
    CHECK(s->doc->layers[0].x + aligned.x == 8 && s->doc->layers[0].y + aligned.y == 3);
    CHECK(s->history.count == states + 1);
    CHECK(!edit_layer_align(&ed, ED_ALIGN_RIGHT));
    CHECK(s->history.count == states + 1);
    edit_undo(&ed);
    CHECK(s->doc->layers[0].x == -2);
    CHECK(edit_reveal_all(&ed));
    CHECK(s->doc->width == 12 && s->doc->height == 8);
    CHECK(px_doc_sample(s->doc, 0, 3, false).r == 10);
    CHECK(s->doc->layers[0].mask->width == s->doc->layers[0].pixels->width);
    edit_undo(&ed);
    CHECK(s->doc->width == 10 && s->doc->layers[0].x == -2);
    edit_redo(&ed);
    CHECK(edit_trim(&ed, PX_TRIM_TRANSPARENT, ED_TRIM_ALL));
    CHECK(s->doc->width == 2 && s->doc->height == 2);
    CHECK(px_doc_sample(s->doc, 1, 1, true).r == 10);
    CHECK(!edit_trim(&ed, PX_TRIM_TRANSPARENT, ED_TRIM_ALL));
    CHECK(!edit_trim(&ed, PX_TRIM_TRANSPARENT, 32 | ED_TRIM_ALL));
    edit_undo(&ed);
    CHECK(s->doc->width == 12 && s->doc->height == 8);
    select_rect(s, px_rect(4, 2, 4, 4));
    CHECK(edit_layer_align(&ed, ED_ALIGN_HCENTER));
    PxRect bounds;
    CHECK(px_raster_content_bounds(s->doc->layers[0].pixels, &bounds));
    CHECK(bounds.x + s->doc->layers[0].x == 5);
    editor_free(&ed);
}

static void click(Editor *ed, float x, float y) {
    editor_pointer_press(ed, x, y, ED_BUTTON_PRIMARY, 0);
    editor_pointer_release(ed, x, y, ED_BUTTON_PRIMARY, 0);
}

static void test_polygon_and_gradients(void) {
    Editor ed;
    Session *s = setup(&ed, 32, 32);
    editor_set_tool(&ed, TOOL_POLYGON_LASSO);
    int states = s->history.count;
    click(&ed, 2, 2);
    click(&ed, 20, 2);
    click(&ed, 20, 20);
    CHECK(s->history.count == states && !ed.dragging);
    CHECK(editor_key(&ed, ED_KEY_BACKSPACE, 0));
    click(&ed, 20, 25);
    CHECK(editor_key(&ed, ED_KEY_ENTER, 0));
    CHECK(s->history.count == states + 1);
    CHECK(px_mask_get(s->doc->selection, 15, 5) == 255);
    CHECK(px_mask_get(s->doc->selection, 2, 20) == 0);
    click(&ed, 5, 5);
    click(&ed, 25, 5);
    CHECK(editor_key(&ed, ED_KEY_ESCAPE, 0));
    CHECK(s->history.count == states + 1);
    click(&ed, 5, 5);
    click(&ed, 25, 5);
    editor_set_tool(&ed, TOOL_BRUSH);
    editor_set_tool(&ed, TOOL_POLYGON_LASSO);
    editor_key(&ed, ED_KEY_ENTER, 0); /* may dispatch the disabled crop command */
    CHECK(s->history.count == states + 1);
    editor_free(&ed);

    s = setup(&ed, 7, 7);
    PxRect dirty;
    PxColor8 black = px_rgba(0,0,0,255), white = px_rgba(255,255,255,255);
    CHECK(px_draw_gradient(s->doc, 3.5f, 3.5f, 5.5f, 3.5f, PX_GRADIENT_REFLECTED, black, white, 1, &dirty));
    CHECK(px_doc_sample(s->doc, 1, 3, false).r == 255);
    CHECK(px_doc_sample(s->doc, 3, 3, false).r == 0);
    CHECK(px_doc_sample(s->doc, 5, 3, false).r == 255);
    CHECK(px_draw_gradient(s->doc, 3.5f, 3.5f, 5.5f, 3.5f, PX_GRADIENT_DIAMOND, black, white, 1, &dirty));
    CHECK(px_doc_sample(s->doc, 4, 4, false).r == 255);
    CHECK(px_draw_gradient(s->doc, 3.5f, 3.5f, 5.5f, 3.5f, PX_GRADIENT_ANGLE, black, white, 1, &dirty));
    CHECK(px_doc_sample(s->doc, 5, 3, false).r == 0);
    CHECK_NEAR(px_doc_sample(s->doc, 3, 1, false).r, 64, 1);
    CHECK_NEAR(px_doc_sample(s->doc, 1, 3, false).r, 128, 1);
    CHECK_NEAR(px_doc_sample(s->doc, 3, 5, false).r, 191, 1);
    editor_free(&ed);
}

static void drag_to(Editor *ed, float x0, float y0, float x1, float y1, int mods) {
    editor_pointer_press(ed, x0, y0, ED_BUTTON_PRIMARY, mods);
    editor_pointer_move(ed, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, mods, true);
    editor_pointer_move(ed, x1, y1, mods, true);
    editor_pointer_release(ed, x1, y1, ED_BUTTON_PRIMARY, mods);
}

static void test_shapes(void) {
    Editor ed;
    Session *s = setup(&ed, 32, 32);
    ed.prefs.snap = false; /* coordenadas exatas: as bordas atrairiam os pontos */
    ed.ts.fg = px_rgba(255, 0, 0, 255);
    int layers = s->doc->layer_count, states = s->history.count;

    /* Retângulo: camada nova, um estado no histórico, desfazer remove a camada. */
    ed.ts.shape_vector = false; /* modo Pixels; o modo Forma está em test_path.c e test_qt_ui.py */
    editor_set_tool(&ed, TOOL_SHAPE_RECT);
    drag_to(&ed, 4, 4, 12, 10, 0);
    CHECK(s->doc->layer_count == layers + 1);
    CHECK(s->history.count == states + 1);
    CHECK(strcmp(px_doc_active_layer(s->doc)->name, "Retângulo") == 0);
    PxColor8 c = px_doc_sample(s->doc, 6, 6, false);
    CHECK(c.r == 255 && c.a == 255);
    CHECK(px_doc_sample(s->doc, 12, 6, false).a == 0);
    CHECK(px_doc_sample(s->doc, 6, 10, false).a == 0);
    edit_undo(&ed);
    CHECK(s->doc->layer_count == layers);
    edit_redo(&ed);
    CHECK(s->doc->layer_count == layers + 1);

    /* Clique sem arrasto não muda nada. */
    states = s->history.count;
    drag_to(&ed, 20, 20, 20, 20, 0);
    CHECK(s->history.count == states && s->doc->layer_count == layers + 1);

    /* Elipse na camada ativa; Shift = círculo, Alt = a partir do centro. */
    ed.ts.shape_new_layer = false;
    editor_set_tool(&ed, TOOL_SHAPE_ELLIPSE);
    drag_to(&ed, 20, 20, 26, 22, ED_MOD_SHIFT | ED_MOD_ALT);
    CHECK(s->doc->layer_count == layers + 1);
    CHECK(s->history.count == states + 1);
    CHECK(px_doc_sample(s->doc, 20, 15, false).a > 0);  /* Shift estendeu a altura */
    CHECK(px_doc_sample(s->doc, 14, 14, false).a == 0); /* canto fora do círculo */
    CHECK(px_doc_sample(s->doc, 6, 6, false).a == 255); /* retângulo continua na mesma camada */

    /* Camada ativa bloqueada recusa o gesto sem estado no histórico. */
    px_doc_active_layer(s->doc)->locked = true;
    states = s->history.count;
    drag_to(&ed, 2, 2, 8, 8, 0);
    CHECK(s->history.count == states && !ed.dragging);
    px_doc_active_layer(s->doc)->locked = false;

    /* Linha: largura e recorte pela seleção, em camada nova. */
    select_rect(s, px_rect(0, 0, 16, 32));
    ed.ts.shape_new_layer = true;
    ed.ts.line_width = 2;
    editor_set_tool(&ed, TOOL_SHAPE_LINE);
    layers = s->doc->layer_count;
    drag_to(&ed, 2, 28, 30, 28, 0);
    CHECK(s->doc->layer_count == layers + 1);
    CHECK(px_doc_sample(s->doc, 8, 27, false).a == 255);
    CHECK(px_doc_sample(s->doc, 8, 25, false).a == 0);
    CHECK(px_doc_sample(s->doc, 20, 27, false).a == 0); /* fora da seleção */

    /* Forma inteira fora da seleção: nenhuma camada vazia fica para trás. */
    layers = s->doc->layer_count;
    states = s->history.count;
    drag_to(&ed, 20, 2, 30, 2, 0);
    CHECK(s->doc->layer_count == layers && s->history.count == states);

    CHECK(tool_for_key('U', TOOL_BRUSH) == TOOL_SHAPE_RECT);
    CHECK(tool_for_key('U', TOOL_SHAPE_RECT) == TOOL_SHAPE_ELLIPSE);
    CHECK(tool_for_key('U', TOOL_SHAPE_LINE) == TOOL_SHAPE_POLYGON);
    CHECK(tool_for_key('U', TOOL_SHAPE_POLYGON) == TOOL_SHAPE_RECT);
    CHECK(tool_for_key('P', TOOL_BRUSH) == TOOL_PEN);
    editor_free(&ed);
}

static void test_pen(void) {
    Editor ed;
    Session *s = setup(&ed, 32, 32);
    ed.prefs.snap = false;
    editor_set_tool(&ed, TOOL_PEN);
    int states = s->history.count;

    /* Pontos de canto + Enter: seleção poligonal. */
    click(&ed, 4, 4);
    click(&ed, 20, 4);
    click(&ed, 20, 20);
    CHECK(s->history.count == states && !ed.dragging);
    OverlayList list = {0};
    editor_overlays(&ed, &list);
    CHECK(list.count >= 2 && list.items[0].kind == OVERLAY_PATH);
    CHECK(editor_key(&ed, ED_KEY_ENTER, 0));
    CHECK(s->history.count == states + 1);
    CHECK(px_mask_get(s->doc->selection, 15, 6) == 255);
    CHECK(px_mask_get(s->doc->selection, 6, 15) == 0);

    /* Arrastar cria curvas; clicar no primeiro ponto fecha. */
    click(&ed, 4, 4);
    drag_to(&ed, 28, 4, 28, 12, 0);
    click(&ed, 4, 28);
    click(&ed, 4, 4);
    CHECK(s->history.count == states + 2);
    CHECK(px_mask_get(s->doc->selection, 16, 17) > 0); /* fora do triângulo reto, dentro da curva */
    CHECK(px_mask_get(s->doc->selection, 16, 2) > 0);
    CHECK(px_mask_get(s->doc->selection, 26, 26) == 0);

    /* Esc, Backspace e troca de ferramenta abandonam sem histórico. */
    click(&ed, 5, 5);
    click(&ed, 25, 5);
    CHECK(editor_key(&ed, ED_KEY_BACKSPACE, 0));
    CHECK(editor_key(&ed, ED_KEY_ESCAPE, 0));
    click(&ed, 5, 5);
    click(&ed, 25, 5);
    editor_set_tool(&ed, TOOL_BRUSH);
    editor_set_tool(&ed, TOOL_PEN);
    list.count = 0;
    editor_overlays(&ed, &list);
    CHECK(list.count == 0);
    CHECK(s->history.count == states + 2);
    editor_free(&ed);
}

/* Arquivos de teste ficam na pasta atual (a de build, pelo CTest) ou em OPENPIXSTUDIO_TEST_DIR. */
static void temp_path(char *out, size_t size, const char *name) {
    const char *dir = getenv("OPENPIXSTUDIO_TEST_DIR");
    snprintf(out, size, "%s/%s", dir ? dir : ".", name);
}

static void test_export_options(void) {
    Editor ed;
    Session *s = setup(&ed, 40, 20);
    PxRaster *pixels = px_doc_active_layer(s->doc)->pixels;
    uint32_t seed = 7; /* ruído: a qualidade JPEG passa a mudar o tamanho do arquivo */
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 40; ++x) {
            uint8_t *p = px_raster_at(pixels, x, y);
            seed = seed * 1103515245u + 12345u;
            p[0] = 255;
            p[1] = (uint8_t)(seed >> 16);
            p[2] = (uint8_t)(seed >> 8);
            p[3] = 128;
        }
    char png[512], jpg[512];
    temp_path(png, sizeof png, "openpixstudio_exportação.png");
    temp_path(jpg, sizeof jpg, "openpixstudio_exportação.jpg");

    /* Metade do tamanho, com transparência. */
    PxExportOptions o = px_export_defaults(PX_FORMAT_PNG);
    o.width = 20;
    o.height = 10;
    CHECK(editor_export_with(&ed, png, &o));
    PxDocument *back = px_image_load(png, NULL, 0);
    CHECK(back && back->width == 20 && back->height == 10);
    if (back) CHECK_NEAR(px_doc_sample(back, 5, 5, false).a, 128, 2);
    px_doc_free(back);

    /* Sem transparência: composto sobre branco. */
    o.transparent = false;
    CHECK(editor_export_with(&ed, png, &o));
    back = px_image_load(png, NULL, 0);
    if (back) {
        PxColor8 c = px_doc_sample(back, 5, 5, false);
        CHECK(c.a == 255 && c.r == 255);
    }
    px_doc_free(back);

    /* Recusas: extensão de outro formato e limites. */
    o = px_export_defaults(PX_FORMAT_JPEG);
    CHECK(!editor_export_with(&ed, png, &o));
    o = px_export_defaults(PX_FORMAT_PNG);
    o.width = PX_MAX_DIM + 1;
    o.height = 5;
    CHECK(!editor_export_with(&ed, png, &o));
    o.width = 10;
    o.height = 0;
    CHECK(!px_export_options_valid(&o));
    o = px_export_defaults(PX_FORMAT_JPEG);
    o.quality = 0;
    CHECK(!px_export_options_valid(&o));
    CHECK(px_image_format_for_path("a.TIFF") == PX_FORMAT_TIFF && px_image_format_for_path("a.webp") < 0);

    /* JPEG: a qualidade usada vira o padrão; a estimativa acompanha a qualidade. */
    o = px_export_defaults(PX_FORMAT_JPEG);
    o.quality = 40;
    CHECK(editor_export_with(&ed, jpg, &o));
    CHECK(ed.prefs.jpeg_quality == 40);
    double low = 0, high = 0;
    o.quality = 10;
    CHECK(editor_export_estimate(&ed, &o, &low) && low > 0);
    o.quality = 100;
    CHECK(editor_export_estimate(&ed, &o, &high) && high > low);
    o.quality = 101;
    CHECK(!editor_export_estimate(&ed, &o, &high) && high == 0);

    /* Acima de ~256 mil pixels a estimativa extrapola pela área: TIFF sem compressão é previsível. */
    PxDocument *big = px_doc_new(600, 600, px_rgba(1, 2, 3, 255));
    double tiff = 0;
    PxExportOptions t = px_export_defaults(PX_FORMAT_TIFF);
    CHECK(px_image_estimate(big, &t, &tiff));
    CHECK(tiff > 600.0 * 600.0 * 4.0 * 0.98 && tiff < 600.0 * 600.0 * 4.0 * 1.02);
    px_doc_free(big);
    px_remove_file(png);
    px_remove_file(jpg);
    editor_free(&ed);
}

static void test_named_document(void) {
    Editor ed;
    editor_init(&ed, NULL);
    PxColor8 black = px_rgba(0, 0, 0, 255);
    CHECK(editor_new_document_named(&ed, 30, 20, black, 300, "  Capa çã\n "));
    Session *s = editor_session(&ed);
    CHECK(strcmp(s->name, "Capa çã") == 0);
    CHECK(s->doc->ppi == 300.0f);
    PxColor8 c = px_doc_sample(s->doc, 1, 1, false);
    CHECK(c.r == 0 && c.a == 255);
    CHECK(!editor_new_document_named(&ed, 30, 20, black, NAN, "x"));
    CHECK(!editor_new_document_named(&ed, 0, 20, black, 72, "x"));
    CHECK(!editor_new_document_named(&ed, 30, PX_MAX_DIM + 1, black, 72, "x"));
    CHECK(!editor_new_document_named(&ed, 30, 20, black, 0.5f, "x"));
    CHECK(ed.session_count == 1);
    char long_name[400] = "";
    for (int i = 0; i < 150; ++i) strcat(long_name, "é");
    CHECK(editor_new_document_named(&ed, 8, 8, black, 72, long_name));
    size_t length = strlen(editor_session(&ed)->name);
    CHECK(length > 0 && length < SESSION_NAME_MAX && length % 2 == 0); /* nenhum "é" cortado ao meio */
    CHECK(editor_new_document_named(&ed, 8, 8, black, 72, "   "));
    CHECK(strncmp(editor_session(&ed)->name, "Sem título-", strlen("Sem título-")) == 0);
    editor_free(&ed);
}

int main(void) {
    test_fill_and_stroke();
    test_clipboard();
    test_selection_colors();
    test_arrange();
    test_polygon_and_gradients();
    test_shapes();
    test_pen();
    test_export_options();
    test_named_document();
    printf("Basic editing: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
