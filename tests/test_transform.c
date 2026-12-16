#include "test.h"
#include <stdlib.h>
#include "core/px_effect.h"
#include "core/px_transform.h"
#include "core/px_composite.h"
#include "editor/edit_transform.h"
#include "editor/edit_ops.h"

#include <limits.h>
#include <string.h>

int g_checks = 0;
int g_failures = 0;

static PxRaster *sample(void) {
    static const uint8_t rgba[] = {
        255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255,
        255, 255, 0, 128, 0, 255, 255, 64, 88, 99, 77, 0
    };
    return px_raster_from_rgba(3, 2, rgba);
}

static void test_identity_and_quarter_turn(void) {
    PxRaster *src = sample(), *out = NULL;
    PxTransform t = {1, 1, 0};
    CHECK(px_raster_transform(src, &t, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    CHECK(out == src);
    CHECK(out->refcount == 2);
    px_raster_release(out);
    t.degrees_clockwise = 90;
    PxRect bounds;
    CHECK(px_transform_bounds(3, 2, &t, &bounds) == PX_TRANSFORM_OK);
    CHECK(bounds.w == 2 && bounds.h == 3 && bounds.x == 0 && bounds.y == -1);
    CHECK(px_raster_transform(src, &t, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    PxRaster *expected = px_raster_rotated(src, 1);
    CHECK(memcmp(out->data, expected->data, px_raster_bytes(expected)) == 0);
    px_raster_release(out);
    t.degrees_clockwise = -270;
    CHECK(px_raster_transform(src, &t, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    CHECK(memcmp(out->data, expected->data, px_raster_bytes(expected)) == 0);
    px_raster_release(out);
    px_raster_release(expected);
    px_raster_release(src);
}

static void test_alpha_and_arbitrary_rotation(void) {
    const uint8_t rgba[] = {255, 0, 0, 255, 0, 0, 255, 0};
    PxRaster *src = px_raster_from_rgba(2, 1, rgba), *out = NULL;
    PxTransform t = {2, 1, 0};
    CHECK(px_raster_transform(src, &t, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    const uint8_t *p = px_raster_at(out, 1, 0);
    CHECK(p[0] == 255 && p[1] == 0 && p[2] == 0 && p[3] == 191);
    CHECK(memcmp(src->data, rgba, sizeof rgba) == 0);
    px_raster_release(out);
    px_raster_release(src);

    src = px_raster_new_filled(2, 2, px_rgba(12, 34, 56, 255));
    t = (PxTransform){1, 1, 45};
    CHECK(px_raster_transform(src, &t, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    CHECK(out->width == 3 && out->height == 3);
    CHECK(px_raster_at(out, 1, 1)[3] == 255);
    CHECK(px_raster_at(out, 0, 0)[3] < 255);
    for (int i = 0; i < 9; ++i) {
        p = out->data + i * 4;
        if (p[3]) CHECK(p[0] == 12 && p[1] == 34 && p[2] == 56);
    }
    px_raster_release(out);
    px_raster_release(src);
}

static void test_reject_invalid_geometry(void) {
    PxRaster *src = sample(), *out = NULL;
    PxTransform invalid[] = {{0, 1, 0}, {-1, 1, 0}, {NAN, 1, 0}, {1, INFINITY, 0}, {1, 1, NAN}};
    for (size_t i = 0; i < PX_ARRAY_LEN(invalid); ++i) {
        CHECK(px_raster_transform(src, &invalid[i], PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_INVALID);
        CHECK(out == NULL);
    }
    PxTransform huge = {PX_MAX_DIM, 1, 0};
    CHECK(px_raster_transform(src, &huge, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_TOO_LARGE);
    CHECK(out == NULL);
    PxRect bounds;
    CHECK(px_transform_bounds(PX_MAX_DIM, PX_MAX_DIM, &(PxTransform){1,1,45}, &bounds) == PX_TRANSFORM_TOO_LARGE);
    CHECK(px_rect_is_empty(bounds));
    px_raster_release(src);
}

static void test_editor_atomic_history_and_off_canvas(void) {
    Editor ed;
    editor_init(&ed, NULL);
    PxDocument *doc = px_doc_new_empty(4, 4);
    px_doc_push_layer(doc, sample(), -5, 7, "Fora do canvas");
    px_doc_select_all(doc);
    editor_add_session(&ed, doc, NULL, "Teste", "Novo");
    Session *session = editor_session(&ed);
    PxMask *selection = session->doc->selection;
    PxRaster *original = px_raster_retain(session->doc->layers[0].pixels);
    int before = session->history.count;
    CHECK(edit_layer_transform(&ed, &(PxTransform){1,1,0}, 0, 0));
    CHECK(session->history.count == before);
    CHECK(edit_layer_transform(&ed, &(PxTransform){1,1,90}, 10, -3));
    CHECK(session->history.count == before + 1);
    PxLayer *layer = &session->doc->layers[0];
    CHECK(layer->x == 5 && layer->y == 3);
    CHECK(layer->pixels->width == 2 && layer->pixels->height == 3);
    CHECK(session->doc->width == 4 && session->doc->height == 4);
    CHECK(session->doc->selection == selection);
    CHECK(layer->visible && !layer->locked);
    edit_undo(&ed);
    layer = &session->doc->layers[0];
    CHECK(layer->x == -5 && layer->y == 7);
    CHECK(memcmp(layer->pixels->data, original->data, px_raster_bytes(original)) == 0);
    edit_redo(&ed);
    CHECK(session->doc->layers[0].pixels->width == 2);

    layer = &session->doc->layers[0];
    PxRaster *unchanged = layer->pixels;
    before = session->history.count;
    CHECK(!edit_layer_transform(&ed, &(PxTransform){0,1,0}, 0, 0));
    CHECK(!edit_layer_transform(&ed, &(PxTransform){1,1,0}, INT_MAX, INT_MIN));
    layer->locked = true;
    CHECK(!edit_layer_transform(&ed, &(PxTransform){2,2,0}, 0, 0));
    layer->locked = false;
    ed.dragging = true;
    CHECK(!edit_layer_transform(&ed, &(PxTransform){2,2,0}, 0, 0));
    ed.dragging = false;
    CHECK(session->history.count == before);
    CHECK(layer->pixels == unchanged && layer->x == 5 && layer->y == 3);
    px_raster_release(original);
    editor_free(&ed);
}

static void test_non_cumulative_preview(void) {
    Editor ed;
    editor_init(&ed, NULL);
    PxDocument *doc = px_doc_new_empty(20, 20);
    px_doc_push_layer(doc, sample(), 4, 5, "Preview");
    doc->layers[0].mask = px_mask_new_filled(3, 2, 128);
    doc->layers[0].mask_enabled = true;
    px_doc_select_all(doc);
    editor_add_session(&ed, doc, NULL, "Preview", "Novo");
    Session *session = editor_session(&ed);
    PxRaster *source = doc->layers[0].pixels;
    PxMask *mask = doc->layers[0].mask, *selection = doc->selection;
    PxRaster *a = edit_layer_transform_preview(&ed, &(PxTransform){2,2,45}, 1, 2);
    PxRaster *b = edit_layer_transform_preview(&ed, &(PxTransform){1.5,1.5,90}, 3, 4);
    CHECK(a != NULL && b != NULL);
    CHECK(doc->layers[0].pixels == source && doc->layers[0].x == 4);
    CHECK(doc->layers[0].mask == mask && doc->selection == selection);
    CHECK(mask->data[0] == 128 && selection->data[0] == 255);
    CHECK(session->history.count == 1 && !session_is_modified(session));
    CHECK(edit_layer_transform_preview(&ed, &(PxTransform){0,1,0}, 0,0) == NULL);
    CHECK(edit_layer_transform(&ed, &(PxTransform){1.5,1.5,90}, 3,4));
    PxRaster *committed = px_composite(doc);
    CHECK(memcmp(b->data, committed->data, px_raster_bytes(b)) == 0);
    CHECK(session->history.count == 2);
    edit_undo(&ed);
    CHECK(editor_session(&ed)->doc->layers[0].pixels == source);
    px_raster_release(a);
    px_raster_release(b);
    px_raster_release(committed);
    editor_free(&ed);
}

/* Moldura reaproveitada (P2-2): cada quadro refeito só onde muda é igual à composição
 * completa do mesmo quadro; com um desfoque de ajuste a área cresce pelo halo; mudar o
 * documento entre quadros recomeça a moldura. */
static void check_frames(Editor *ed, bool structure) {
    EditPreviewFrame f = {0};
    const PxTransform steps[] = {{1.0, 1.0, 0.0}, {1.2, 1.2, 10.0}, {0.8, 0.9, -25.0}, {1.0, 1.0, 0.0}};
    const int moves[][2] = {{3, 2}, {20, 9}, {-6, 30}, {0, 0}};
    Session *s = editor_session(ed);
    for (size_t i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        CHECK(edit_layer_transform_preview_frame(ed, &steps[i], moves[i][0], moves[i][1], &f));
        PxRaster *fresh = edit_layer_transform_preview(ed, &steps[i], moves[i][0], moves[i][1]);
        CHECK(fresh && f.frame && memcmp(fresh->data, f.frame->data, px_raster_bytes(fresh)) == 0);
        if (i == 0) CHECK(f.changed.w == s->doc->width && f.changed.h == s->doc->height);
        else CHECK(f.changed.w * f.changed.h < s->doc->width * s->doc->height); /* só a área da camada */
        px_raster_release(fresh);
    }
    /* quatro cantos usam a mesma moldura */
    const PxLayer *l = px_doc_active_layer(s->doc);
    double quad[8] = {l->x + 2.0, l->y + 0.0, l->x + l->pixels->width + 6.0, l->y + 3.0,
                      l->x + l->pixels->width + 0.0, l->y + l->pixels->height + 5.0, l->x - 4.0, l->y + l->pixels->height + 0.0};
    CHECK(edit_layer_transform_quad_preview_frame(ed, quad, &f));
    PxRaster *fresh = edit_layer_transform_quad_preview(ed, quad);
    CHECK(fresh && memcmp(fresh->data, f.frame->data, px_raster_bytes(fresh)) == 0);
    px_raster_release(fresh);
    /* o documento mudou: o próximo quadro é inteiro de novo */
    session_invalidate_all(s);
    CHECK(edit_layer_transform_preview_frame(ed, &steps[1], 1, 1, &f));
    CHECK(f.changed.w == s->doc->width && f.changed.h == s->doc->height);
    /* geometria inválida solta a moldura */
    CHECK(!edit_layer_transform_preview_frame(ed, &(PxTransform){0, 1, 0}, 0, 0, &f));
    CHECK(f.frame == NULL);
    (void)structure;
    edit_preview_frame_release(&f);
}

static void test_reused_preview_frame(void) {
    Editor ed;
    editor_init(&ed, NULL);
    PxDocument *doc = px_doc_new(160, 120, px_rgba(30, 60, 90, 255));
    PxRaster *spot = px_raster_new(30, 20);
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 30; ++x) {
            uint8_t *p = px_raster_at(spot, x, y);
            p[0] = (uint8_t)(x * 8); p[1] = (uint8_t)(y * 12); p[2] = 200; p[3] = (uint8_t)(x % 3 ? 255 : 120);
        }
    int index = px_doc_add_layer_with_pixels(doc, spot, 50, 40, "Mancha");
    doc->active = index;
    editor_add_session(&ed, doc, NULL, "Moldura", "Novo");
    check_frames(&ed, false);

    /* com estrutura: um desfoque de ajuste por cima espalha a mudança pelo halo */
    PxDocument *d = editor_session(&ed)->doc;
    PxEffect fx;
    px_effect_init(&fx, PX_FX_GAUSSIAN_BLUR);
    px_effect_set(&fx, "radius", 2.0f);
    int ai = px_doc_add_layer(d, "Desfoque");
    d->layers[ai].kind = PX_LAYER_ADJUSTMENT;
    d->layers[ai].adjustment = malloc(sizeof *d->layers[ai].adjustment);
    *d->layers[ai].adjustment = fx;
    d->active = index;
    session_invalidate_all(editor_session(&ed));
    check_frames(&ed, true);
    editor_free(&ed);
}

int main(void) {
    test_non_cumulative_preview();
    test_reused_preview_frame();
    test_identity_and_quarter_turn();
    test_alpha_and_arbitrary_rotation();
    test_reject_invalid_geometry();
    test_editor_atomic_history_and_off_canvas();
    printf("Transform: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
