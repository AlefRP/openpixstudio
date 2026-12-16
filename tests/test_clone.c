#include "test.h"
#include "core/px_clone.h"
#include "editor/commands.h"
#include "editor/edit_ops.h"

#include <string.h>

int g_checks, g_failures;

static PxBrush hard_brush(float size) {
    PxBrush b;
    px_brush_init(&b, size, 1.0f);
    b.spacing = 0.1f;
    return b;
}

static void color(PxDocument *d, int x, int y, PxColor8 c) {
    PxLayer *l = px_doc_active_layer(d);
    uint8_t *p = px_raster_at(l->pixels, x - l->x, y - l->y);
    p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = c.a;
}

static const uint8_t *pixel(const PxDocument *d, int x, int y) {
    const PxLayer *l = &d->layers[d->active];
    return px_raster_at(l->pixels, x - l->x, y - l->y);
}

static void test_snapshot_and_alpha(void) {
    PxDocument *d = px_doc_new(8, 4, px_rgba(0, 0, 0, 0));
    color(d, 1, 1, px_rgba(255, 0, 0, 255));
    PxBrush b = hard_brush(1);
    PxCloneStroke s;
    CHECK(px_clone_begin(&s, d, &b, -1, 0));
    px_clone_to(&s, d, 2.5f, 1.5f);
    px_clone_to(&s, d, 3.5f, 1.5f);
    CHECK(pixel(d, 2, 1)[0] == 255 && pixel(d, 2, 1)[3] == 255);
    CHECK(pixel(d, 3, 1)[3] == 0); /* no feedback from the pixel just cloned */
    CHECK(px_clone_changed(&s));
    px_clone_end(&s);

    color(d, 1, 1, px_rgba(255, 0, 0, 128));
    color(d, 5, 1, px_rgba(0, 0, 255, 255));
    CHECK(px_clone_begin(&s, d, &b, -4, 0));
    px_clone_to(&s, d, 5.5f, 1.5f);
    CHECK_NEAR(pixel(d, 5, 1)[0], 128, 1);
    CHECK_NEAR(pixel(d, 5, 1)[2], 127, 1);
    CHECK(pixel(d, 5, 1)[3] == 255);
    px_clone_end(&s);
    px_doc_free(d);
}

static void test_selection_opacity_and_invalid(void) {
    PxDocument *d = px_doc_new(8, 4, px_rgba(0, 0, 0, 0));
    color(d, 1, 1, px_rgba(255, 0, 0, 255));
    PxBrush b = hard_brush(1);
    b.opacity = 0.5f;
    d->selection = px_mask_new(8, 4);
    d->selection->data[1 * 8 + 5] = 128;
    PxCloneStroke s;
    CHECK(px_clone_begin(&s, d, &b, -4, 0));
    px_clone_to(&s, d, 5.5f, 1.5f);
    px_clone_to(&s, d, 5.5f, 1.5f);
    CHECK_NEAR(pixel(d, 5, 1)[3], 64, 1);
    CHECK(pixel(d, 4, 1)[3] == 0);
    px_clone_end(&s);
    d->layers[0].locked = true;
    CHECK(!px_clone_begin(&s, d, &b, 0, 0));
    d->layers[0].locked = false;
    b.size = NAN;
    CHECK(!px_clone_begin(&s, d, &b, 0, 0));
    b.size = 1;
    CHECK(!px_clone_begin(&s, d, &b, 2147483647, 0));
    px_doc_free(d);
}

static void test_offsets_and_noop_bounds(void) {
    PxDocument *d = px_doc_new_empty(12, 8);
    PxRaster *r = px_raster_new_filled(3, 2, px_rgba(20, 80, 180, 255));
    px_doc_push_layer(d, r, 2, 3, "Source");
    d->active = 0;
    PxBrush b = hard_brush(1);
    PxCloneStroke s;
    CHECK(px_clone_begin(&s, d, &b, 40, 0));
    px_clone_to(&s, d, 6.5f, 3.5f);
    CHECK(!px_clone_changed(&s));
    px_clone_end(&s);
    CHECK(d->layers[0].pixels == r);
    CHECK(d->layers[0].x == 2 && d->layers[0].y == 3);
    CHECK(d->layers[0].pixels->width == 3 && d->layers[0].pixels->height == 2);
    CHECK(px_clone_begin(&s, d, &b, -4, 0));
    px_clone_to(&s, d, 6.5f, 3.5f);
    CHECK(pixel(d, 6, 3)[0] == 20 && pixel(d, 6, 3)[3] == 255);
    px_clone_end(&s);
    px_doc_free(d);
}

static void click(Editor *ed, float x, float y, int mods) {
    editor_pointer_press(ed, x, y, ED_BUTTON_PRIMARY, mods);
    editor_pointer_release(ed, x, y, ED_BUTTON_PRIMARY, mods);
}

static void test_editor_history_and_identity(void) {
    Editor ed;
    editor_init(&ed, NULL);
    editor_new_document(&ed, 16, 8, px_rgba(0, 0, 0, 0), 72);
    Session *ses = editor_session(&ed);
    ses->fit_pending = false;
    ses->view.zoom = 1; ses->view.pan_x = ses->view.pan_y = 0;
    color(ses->doc, 1, 1, px_rgba(255, 0, 0, 255));
    color(ses->doc, 2, 1, px_rgba(0, 255, 0, 255));
    session_commit(ses, "Fixture");
    ed.ts.clone = hard_brush(1);
    CHECK(editor_key(&ed, 'S', 0));
    CHECK(ed.tool == TOOL_CLONE);
    int count = ses->history.count;
    click(&ed, 5.5f, 1.5f, 0);
    CHECK(ses->history.count == count); /* no source */
    CHECK(strstr(ed.status, "Alt+clique") != NULL);
    click(&ed, 1.5f, 1.5f, ED_MOD_ALT);
    CHECK(ses->history.count == count); /* sampling is not an edit */
    editor_pointer_press(&ed, 5.5f, 1.5f, ED_BUTTON_PRIMARY, 0);
    editor_pointer_move(&ed, 6.5f, 1.5f, 0, true);
    editor_pointer_release(&ed, 6.5f, 1.5f, ED_BUTTON_PRIMARY, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(pixel(ses->doc, 5, 1)[0] == 255);
    CHECK(pixel(ses->doc, 6, 1)[1] == 255);
    CHECK(command_run(&ed, CMD_UNDO));
    CHECK(pixel(ses->doc, 5, 1)[3] == 0);
    CHECK(command_run(&ed, CMD_REDO));
    CHECK(pixel(ses->doc, 5, 1)[0] == 255);
    int after = ses->history.count;
    ses->doc->layers[0].locked = true;
    click(&ed, 7.5f, 1.5f, 0);
    CHECK(ses->history.count == after);
    ses->doc->layers[0].locked = false;
    edit_layer_new(&ed);
    after = ses->history.count;
    click(&ed, 5.5f, 1.5f, 0);
    CHECK(ses->history.count == after);
    CHECK(strstr(ed.status, "Alt+clique") != NULL);
    click(&ed, 1.5f, 1.5f, ED_MOD_ALT);
    editor_new_document(&ed, 16, 8, px_rgba(0, 0, 0, 0), 72);
    Session *next = editor_session(&ed);
    next->fit_pending = false;
    click(&ed, 5.5f, 1.5f, 0);
    CHECK(next->history.count == 1);
    CHECK(strstr(ed.status, "Alt+clique") != NULL);
    editor_free(&ed);
}

int main(void) {
    test_snapshot_and_alpha();
    test_selection_opacity_and_invalid();
    test_offsets_and_noop_bounds();
    test_editor_history_and_identity();
    printf("Clone: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
