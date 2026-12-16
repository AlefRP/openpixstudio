#include "test.h"
#include "editor/edit_insert.h"
#include "editor/edit_ops.h"
#include "editor/edit_selection.h"
#include "io/px_opx.h"

#include <stdio.h>

#include <limits.h>
#include <string.h>

int g_checks = 0;
int g_failures = 0;

static void setup(Editor *ed) {
    editor_init(ed, NULL);
    PxDocument *doc = px_doc_new(8, 8, px_rgba(255, 255, 255, 255));
    px_doc_push_layer(doc, px_raster_new_filled(1, 1, px_rgba(1, 2, 3, 255)), 0, 0, "Superior 1");
    px_doc_push_layer(doc, px_raster_new_filled(1, 1, px_rgba(4, 5, 6, 255)), 0, 0, "Superior 2");
    doc->layers[0].locked = true;
    px_doc_select_all(doc);
    editor_add_session(ed, doc, NULL, "Teste", "Novo");
}

static void test_copy_padded_rows_and_history(void) {
    /* Last-row padding is intentionally omitted: 2 * 8 bytes + one 4-byte pad. */
    uint8_t data[] = {255,0,0,255, 0,255,0,128, 11,22,33,44, 0,0,255,64, 99,88,77,0};
    const uint8_t expected[] = {255,0,0,255, 0,255,0,128, 0,0,255,64, 99,88,77,0};
    Editor ed;
    setup(&ed);
    Session *s = editor_session(&ed);
    PxRaster *original = s->doc->layers[0].pixels;
    PxMask *selection = s->doc->selection;
    uint32_t upper_id = s->doc->layers[1].id;
    int history = s->history.count;
    CHECK(edit_insert_rgba(&ed, data, sizeof data, 12, 2, 2, -2, 3, "Texto ação"));
    CHECK(s->doc->layer_count == 4 && s->doc->active == 1);
    PxLayer *layer = &s->doc->layers[1];
    CHECK(strcmp(layer->name, "Texto ação") == 0);
    CHECK(layer->x == -2 && layer->y == 3 && layer->pixels->width == 2 && layer->pixels->height == 2);
    CHECK(layer->visible && !layer->locked && layer->opacity == 1.0f && layer->blend == PX_BLEND_NORMAL);
    CHECK(s->doc->layers[0].pixels == original && s->doc->layers[0].locked);
    CHECK(s->doc->layers[2].id == upper_id);
    CHECK(s->doc->selection == selection && s->doc->width == 8 && s->doc->height == 8);
    CHECK(memcmp(layer->pixels->data, expected, sizeof expected) == 0);
    memset(data, 0, sizeof data);
    CHECK(memcmp(layer->pixels->data, expected, sizeof expected) == 0);
    CHECK(s->history.count == history + 1);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Inserir camada") == 0);
    edit_undo(&ed);
    CHECK(s->doc->layer_count == 3 && s->doc->active == 0);
    CHECK(s->doc->layers[0].pixels == original && s->doc->layers[1].id == upper_id);
    edit_redo(&ed);
    CHECK(s->doc->layer_count == 4 && s->doc->active == 1);
    CHECK(memcmp(s->doc->layers[1].pixels->data, expected, sizeof expected) == 0);
    editor_free(&ed);
}

static void test_validation_does_not_mutate(void) {
    Editor ed;
    setup(&ed);
    Session *s = editor_session(&ed);
    const uint8_t pixel[4] = {1,2,3,4};
    int history = s->history.count;
    uint32_t version = s->version, next_id = s->doc->next_id;
    PxRaster *original = s->doc->layers[0].pixels;
    ed.pending_label = "Pendente";
    CHECK(!edit_insert_rgba(&ed, NULL, 4, 4, 1, 1, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 3, 4, 1, 1, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 3, 1, 1, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 0, 1, 1, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 0, 1, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 1, -1, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, SIZE_MAX, SIZE_MAX, PX_MAX_DIM + 1, 1, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, SIZE_MAX, SIZE_MAX, 1, 2, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, SIZE_MAX, SIZE_MAX / 2, 1, 4, 0, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 1, 1, INT_MAX, INT_MIN, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 1, 1, EDITOR_LAYER_OFFSET_LIMIT, 0, NULL));
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 1, 1, 0, -EDITOR_LAYER_OFFSET_LIMIT - 1, NULL));
    ed.dragging = true;
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 1, 1, 0, 0, NULL));
    ed.dragging = false;
    ed.preview.active = true;
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 1, 1, 0, 0, NULL));
    ed.preview.active = false;
    CHECK(s->history.count == history && s->version == version);
    CHECK(s->doc->layer_count == 3 && s->doc->active == 0 && s->doc->next_id == next_id);
    CHECK(s->doc->layers[0].pixels == original && original->data[0] == 255);
    CHECK(ed.pending_label && strcmp(ed.pending_label, "Pendente") == 0);
    ed.pending_label = NULL;
    editor_free(&ed);
}

static void test_single_row_large_stride_and_borrowed_source(void) {
    Editor ed;
    setup(&ed);
    Session *s = editor_session(&ed);
    const uint8_t *borrowed = s->doc->layers[0].pixels->data;
    CHECK(edit_insert_rgba(&ed, borrowed, 4, SIZE_MAX, 1, 1, -EDITOR_LAYER_OFFSET_LIMIT, 0, NULL));
    PxLayer *layer = &s->doc->layers[1];
    CHECK(layer->pixels->data != borrowed);
    CHECK(memcmp(layer->pixels->data, borrowed, 4) == 0);
    CHECK(strncmp(layer->name, "Camada ", 7) == 0);
    editor_free(&ed);

    editor_init(&ed, NULL);
    const uint8_t pixel[4] = {1,2,3,4};
    CHECK(!edit_insert_rgba(&ed, pixel, 4, 4, 1, 1, 0, 0, "Sem documento"));
    CHECK(ed.session_count == 0);
    editor_free(&ed);
}

/* Colocar arquivo (especificacao/20): camada nova achatada, nome do arquivo, um estado. */
static void test_place_file(void) {
    PxDocument *src = px_doc_new(3, 2, px_rgba(10, 20, 30, 255));
    px_doc_push_layer(src, px_raster_new_filled(1, 1, px_rgba(200, 0, 0, 255)), 2, 1, "Ponto");
    char err[256] = "";
    CHECK(px_opx_save(src, "colocar-teste.opx", err, sizeof err));
    px_doc_free(src);

    Editor ed;
    setup(&ed);
    Session *s = editor_session(&ed);
    int layers = s->doc->layer_count, states = s->history.count;
    CHECK(editor_place_path(&ed, "colocar-teste.opx", 0, 0, true));
    CHECK(s->doc->layer_count == layers + 1);
    CHECK(s->history.count == states + 1);
    PxLayer *placed = px_doc_active_layer(s->doc);
    CHECK(strcmp(placed->name, "colocar-teste") == 0);
    CHECK(placed->pixels->width == 3 && placed->pixels->height == 2);
    CHECK(placed->x == 2 && placed->y == 3); /* (8 - 3) / 2, (8 - 2) / 2 */
    const uint8_t *c = px_raster_at(placed->pixels, 2, 1);
    CHECK(c[0] == 200 && c[1] == 0 && c[3] == 255);
    c = px_raster_at(placed->pixels, 0, 0);
    CHECK(c[0] == 10 && c[1] == 20 && c[2] == 30);

    CHECK(editor_place_path(&ed, "colocar-teste.opx", -1, 5, false));
    CHECK(px_doc_active_layer(s->doc)->x == -1 && px_doc_active_layer(s->doc)->y == 5);

    /* arquivo inexistente: nada muda */
    layers = s->doc->layer_count;
    states = s->history.count;
    CHECK(!editor_place_path(&ed, "nao-existe.png", 0, 0, true));
    CHECK(s->doc->layer_count == layers && s->history.count == states);
    edit_undo(&ed);
    CHECK(s->doc->layer_count == layers - 1);
    editor_free(&ed);
    remove("colocar-teste.opx");
}

static void test_selection_from_mask(void) {
    Editor ed;
    setup(&ed);
    Session *s = editor_session(&ed);
    uint8_t mask[64] = {0};
    for (int y = 2; y < 4; ++y)
        for (int x = 1; x < 5; ++x) mask[y * 8 + x] = 255;
    int states = s->history.count;
    CHECK(edit_selection_from_mask(&ed, mask, sizeof mask, 8, 8, PX_SEL_REPLACE));
    CHECK(s->history.count == states + 1);
    PxRect bounds;
    CHECK(s->doc->selection && px_mask_bounds(s->doc->selection, &bounds));
    CHECK(bounds.x == 1 && bounds.y == 2 && bounds.w == 4 && bounds.h == 2);

    /* tamanho errado ou buffer curto: recusado sem mudar a seleção */
    states = s->history.count;
    CHECK(!edit_selection_from_mask(&ed, mask, sizeof mask, 4, 16, PX_SEL_REPLACE));
    CHECK(!edit_selection_from_mask(&ed, mask, 10, 8, 8, PX_SEL_REPLACE));
    CHECK(!edit_selection_from_mask(&ed, NULL, 64, 8, 8, PX_SEL_REPLACE));
    CHECK(s->history.count == states && px_mask_get(s->doc->selection, 1, 2) == 255);

    /* subtrair a mesma máscara esvazia; desfazer devolve */
    CHECK(edit_selection_from_mask(&ed, mask, sizeof mask, 8, 8, PX_SEL_SUBTRACT));
    CHECK(s->doc->selection == NULL);
    edit_undo(&ed);
    CHECK(s->doc->selection && px_mask_get(s->doc->selection, 4, 3) == 255);
    editor_free(&ed);
}

int main(void) {
    test_copy_padded_rows_and_history();
    test_validation_does_not_mutate();
    test_single_row_large_stride_and_borrowed_source();
    test_place_file();
    test_selection_from_mask();
    printf("Insert: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
