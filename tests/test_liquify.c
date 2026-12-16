/*
 * test_liquify.c — Liquefazer (especificacao/25): campo nulo é identidade, cada
 * ferramenta move o conteúdo no sentido esperado, reconstruir volta ao original,
 * entradas inválidas não mudam nada, e a operação do editor grava um estado,
 * respeita seleção e bloqueio e se desfaz.
 *
 * `ctest -R openpixstudio_liquify_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_liquify.h"
#include "editor/edit_liquify.h"
#include "editor/edit_ops.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

static void set(PxRaster *r, int x, int y, int v, int a) {
    uint8_t *p = px_raster_at(r, x, y);
    p[0] = p[1] = p[2] = (uint8_t)v;
    p[3] = (uint8_t)a;
}

/* Fundo branco com um quadrado preto de lado `side` centrado em (cx, cy). */
static PxRaster *square(int w, int h, int cx, int cy, int side) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const bool in = abs(x - cx) * 2 < side && abs(y - cy) * 2 < side;
            set(r, x, y, in ? 0 : 255, 255);
        }
    return r;
}

/* Centro de massa do escuro (255 − canal 0) e área escura. */
static void dark_stats(const PxRaster *r, double *cx, double *cy, double *area) {
    double sx = 0, sy = 0, sum = 0;
    for (int y = 0; y < r->height; ++y)
        for (int x = 0; x < r->width; ++x) {
            const double v = (255 - px_raster_at(r, x, y)[0]) / 255.0;
            sx += v * x;
            sy += v * y;
            sum += v;
        }
    *cx = sum > 0 ? sx / sum : 0;
    *cy = sum > 0 ? sy / sum : 0;
    *area = sum;
}

static PxRaster *rendered(const PxLiquify *f, const PxRaster *src) {
    PxRaster *out = px_raster_clone(src);
    px_liquify_render(f, src, out, px_rect(0, 0, src->width, src->height));
    return out;
}

static void test_identity_and_validation(void) {
    PxLiquify *f = px_liquify_new(32, 24);
    CHECK(f && px_liquify_is_identity(f));
    CHECK(!px_liquify_new(0, 10));
    PxRaster *src = square(32, 24, 16, 12, 8);
    PxRaster *out = rendered(f, src);
    CHECK(memcmp(out->data, src->data, px_raster_bytes(src)) == 0);
    px_raster_release(out);

    PxLiquifyBrush b = {20.0f, 0.5f, 0.5f};
    CHECK(px_liquify_brush_valid(&b));
    PxLiquifyBrush bad = b;
    bad.size = 1.0f;
    CHECK(!px_liquify_brush_valid(&bad));
    bad = b;
    bad.pressure = NAN;
    CHECK(!px_liquify_brush_valid(&bad));
    bad = b;
    bad.density = 1.5f;
    CHECK(!px_liquify_brush_valid(&bad));
    CHECK(px_rect_is_empty(px_liquify_stroke(f, PX_LIQUIFY_PUSH, &bad, 10, 10, 14, 10)));
    CHECK(px_rect_is_empty(px_liquify_stroke(f, PX_LIQUIFY_PUSH, &b, 10, 10, INFINITY, 10)));
    CHECK(px_rect_is_empty(px_liquify_stroke(f, PX_LIQUIFY_TOOL_COUNT, &b, 10, 10, 14, 10)));
    CHECK(px_rect_is_empty(px_liquify_stroke(f, PX_LIQUIFY_PUCKER, &b, -200, -200, -190, -200))); /* fora do campo */
    CHECK(px_liquify_is_identity(f));
    b.pressure = 0.0f;
    CHECK(px_rect_is_empty(px_liquify_stroke(f, PX_LIQUIFY_BLOAT, &b, 16, 12, 16, 12)));
    CHECK(px_liquify_is_identity(f));
    px_raster_release(src);
    px_liquify_free(f);
}

static void test_tools_move_content(void) {
    const int w = 96, h = 96;
    PxRaster *src = square(w, h, 48, 48, 20);
    double cx0, cy0, a0;
    dark_stats(src, &cx0, &cy0, &a0);
    const PxLiquifyBrush b = {60.0f, 0.8f, 0.5f};

    /* empurrar para a direita: o centro do quadrado anda para +x, quase nada em y */
    PxLiquify *f = px_liquify_new(w, h);
    const PxRect dirty = px_liquify_stroke(f, PX_LIQUIFY_PUSH, &b, 40, 48, 56, 48);
    CHECK(!px_rect_is_empty(dirty) && dirty.x < 40 && dirty.x + dirty.w > 56);
    PxRaster *out = rendered(f, src);
    double cx, cy, a;
    dark_stats(out, &cx, &cy, &a);
    CHECK(cx > cx0 + 3.0 && fabs(cy - cy0) < 0.5);
    CHECK(px_raster_at(out, 2, 2)[0] == 255 && px_raster_at(out, 2, 2)[3] == 255); /* longe do pincel: intacto */

    /* reconstruir repetido volta ao original */
    for (int k = 0; k < 40; ++k) px_liquify_stroke(f, PX_LIQUIFY_RECONSTRUCT, &(PxLiquifyBrush){120.0f, 1.0f, 1.0f}, 48, 48, 48, 48);
    px_raster_release(out);
    out = rendered(f, src);
    int diff = 0;
    for (size_t i = 0; i < px_raster_bytes(src); ++i) diff = px_maxi(diff, abs(out->data[i] - src->data[i]));
    CHECK(diff <= 2);
    px_liquify_reset(f);
    CHECK(px_liquify_is_identity(f));
    px_raster_release(out);

    /* contrair encolhe a área escura; inflar aumenta; centro no lugar */
    for (int k = 0; k < 6; ++k) px_liquify_stroke(f, PX_LIQUIFY_PUCKER, &b, 48, 48, 48, 48);
    out = rendered(f, src);
    dark_stats(out, &cx, &cy, &a);
    CHECK(a < a0 * 0.8 && fabs(cx - cx0) < 0.5 && fabs(cy - cy0) < 0.5);
    px_raster_release(out);
    px_liquify_reset(f);
    for (int k = 0; k < 6; ++k) px_liquify_stroke(f, PX_LIQUIFY_BLOAT, &b, 48, 48, 48, 48);
    out = rendered(f, src);
    dark_stats(out, &cx, &cy, &a);
    CHECK(a > a0 * 1.2 && fabs(cx - cx0) < 0.5 && fabs(cy - cy0) < 0.5);
    px_raster_release(out);

    /* girar: um traço à direita do centro desce no sentido horário e sobe no anti-horário */
    PxRaster *bar = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) set(bar, x, y, (abs(y - 48) < 3 && x > 48 && x < 80) ? 0 : 255, 255);
    double bx0, by0, ba0;
    dark_stats(bar, &bx0, &by0, &ba0);
    px_liquify_reset(f);
    for (int k = 0; k < 3; ++k) px_liquify_stroke(f, PX_LIQUIFY_TWIRL_CW, &(PxLiquifyBrush){80.0f, 0.8f, 0.6f}, 48, 48, 48, 48);
    out = rendered(f, bar);
    dark_stats(out, &cx, &cy, &a);
    CHECK(cy > by0 + 2.0); /* y cresce para baixo */
    px_raster_release(out);
    px_liquify_reset(f);
    for (int k = 0; k < 3; ++k) px_liquify_stroke(f, PX_LIQUIFY_TWIRL_CCW, &(PxLiquifyBrush){80.0f, 0.8f, 0.6f}, 48, 48, 48, 48);
    out = rendered(f, bar);
    dark_stats(out, &cx, &cy, &a);
    CHECK(cy < by0 - 2.0);
    px_raster_release(out);
    px_raster_release(bar);
    px_liquify_free(f);
    px_raster_release(src);
}

static void test_alpha_edges(void) {
    /* bilinear premultiplicado: a borda de um quadrado opaco sobre transparente não escurece */
    PxRaster *src = px_raster_new(48, 48);
    for (int y = 16; y < 32; ++y)
        for (int x = 16; x < 32; ++x) {
            uint8_t *p = px_raster_at(src, x, y);
            p[0] = 250, p[1] = 40, p[2] = 10, p[3] = 255;
        }
    PxLiquify *f = px_liquify_new(48, 48);
    px_liquify_stroke(f, PX_LIQUIFY_PUSH, &(PxLiquifyBrush){30.0f, 0.7f, 0.3f}, 20, 24, 27, 26);
    PxRaster *out = rendered(f, src);
    bool clean = true, partial = false;
    for (int y = 0; y < 48; ++y)
        for (int x = 0; x < 48; ++x) {
            const uint8_t *p = px_raster_at(out, x, y);
            if (p[3] == 0) clean &= p[0] == 0 && p[1] == 0 && p[2] == 0;
            else clean &= p[0] >= 248 && p[1] <= 42 && p[2] <= 12;
            partial |= p[3] > 0 && p[3] < 255;
        }
    CHECK(clean && partial);
    /* puxar para dentro a partir da borda do campo traz transparente */
    px_liquify_reset(f);
    PxRaster *full = square(48, 48, 24, 24, 0);
    px_liquify_stroke(f, PX_LIQUIFY_PUSH, &(PxLiquifyBrush){24.0f, 1.0f, 1.0f}, 2, 24, 12, 24);
    px_raster_release(out);
    out = rendered(f, full);
    CHECK(px_raster_at(out, 4, 24)[3] < 255);
    px_raster_release(full);
    px_raster_release(out);
    px_raster_release(src);
    px_liquify_free(f);
}

static void setup(Editor *ed, int w, int h) {
    editor_init(ed, NULL);
    editor_new_document(ed, w, h, px_rgba(255, 255, 255, 255), 72);
}

static void paint_square(Editor *ed) {
    Session *s = editor_session(ed);
    CHECK(px_doc_prepare_layer_edit(s->doc, 0));
    PxLayer *l = &s->doc->layers[0];
    for (int y = 0; y < l->pixels->height; ++y)
        for (int x = 0; x < l->pixels->width; ++x) set(l->pixels, x, y, abs(x - 32) < 10 && abs(y - 32) < 10 ? 0 : 255, 255);
    session_commit(s, "Quadrado");
}

static void test_editor(void) {
    Editor ed;
    setup(&ed, 64, 64);
    paint_square(&ed);
    Session *s = editor_session(&ed);
    const int current = s->history.current;
    PxRaster *before = px_raster_retain(s->doc->layers[0].pixels);
    const PxLiquifyBrush b = {40.0f, 0.8f, 0.5f};

    CHECK(!edit_liquify_stroke(&ed, PX_LIQUIFY_PUSH, &b, 20, 32, 40, 32, NULL)); /* sem abrir */
    CHECK(edit_liquify_begin(&ed));
    const PxRect area = edit_liquify_area(&ed);
    CHECK(area.x == 0 && area.y == 0 && area.w == 64 && area.h == 64);
    CHECK(edit_liquify_stroke(&ed, PX_LIQUIFY_PUSH, &b, 20, 32, 40, 32, NULL));
    CHECK(!edit_liquify_stroke(&ed, PX_LIQUIFY_PUSH, &(PxLiquifyBrush){0.5f, 1, 1}, 20, 32, 40, 32, NULL));
    const PxRaster *pv = edit_liquify_preview(&ed);
    CHECK(pv && memcmp(pv->data, before->data, px_raster_bytes(before)) != 0);
    CHECK(s->doc->layers[0].pixels == before && s->history.current == current); /* documento intocado */
    CHECK(edit_liquify_reset(&ed));
    CHECK(memcmp(edit_liquify_preview(&ed)->data, before->data, px_raster_bytes(before)) == 0);
    CHECK(edit_liquify_end(&ed, false)); /* cancelar */
    CHECK(!edit_liquify_preview(&ed) && s->history.current == current);

    /* confirmar sem mudança não grava */
    CHECK(edit_liquify_begin(&ed));
    CHECK(!edit_liquify_end(&ed, true));
    CHECK(s->history.current == current);

    /* confirmar: um estado "Liquefazer", desfeito volta aos pixels de antes */
    CHECK(edit_liquify_begin(&ed));
    CHECK(edit_liquify_stroke(&ed, PX_LIQUIFY_PUSH, &b, 20, 32, 40, 32, NULL));
    CHECK(edit_liquify_end(&ed, true));
    s = editor_session(&ed);
    CHECK(s->history.current == current + 1);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Liquefazer") == 0);
    CHECK(memcmp(s->doc->layers[0].pixels->data, before->data, px_raster_bytes(before)) != 0);
    edit_undo(&ed);
    s = editor_session(&ed);
    CHECK(memcmp(s->doc->layers[0].pixels->data, before->data, px_raster_bytes(before)) == 0);

    /* seleção: só a metade de cima muda */
    PxMask *m = px_mask_new(64, 64);
    px_mask_fill_rect(m, px_rect(0, 0, 64, 32));
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    session_commit(s, "Selecionar");
    CHECK(edit_liquify_begin(&ed));
    CHECK(edit_liquify_stroke(&ed, PX_LIQUIFY_BLOAT, &(PxLiquifyBrush){50.0f, 1.0f, 0.5f}, 32, 32, 32, 32, NULL));
    CHECK(edit_liquify_stroke(&ed, PX_LIQUIFY_BLOAT, &(PxLiquifyBrush){50.0f, 1.0f, 0.5f}, 32, 32, 32, 32, NULL));
    CHECK(edit_liquify_end(&ed, true));
    s = editor_session(&ed);
    const PxRaster *now = s->doc->layers[0].pixels;
    bool bottom_same = true, top_changed = false;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const bool same = !memcmp(px_raster_at(now, x, y), px_raster_at(before, x, y), 4);
            if (y >= 32) bottom_same &= same;
            else top_changed |= !same;
        }
    CHECK(bottom_same && top_changed);

    /* bloqueio: não abre */
    s->doc->layers[0].locked = true;
    CHECK(!edit_liquify_begin(&ed));
    s->doc->layers[0].locked = false;
    /* aberto ao fechar o editor: liberado sem vazamento (verificado pelo build de depuração) */
    CHECK(edit_liquify_begin(&ed));
    CHECK(edit_liquify_stroke(&ed, PX_LIQUIFY_PUCKER, &b, 32, 32, 32, 32, NULL));
    px_raster_release(before);
    editor_free(&ed);
}

static void test_editor_offset_layer(void) {
    /* camada deslocada para fora da tela: o campo cobre camada ∪ tela e a camada cresce na confirmação */
    Editor ed;
    setup(&ed, 40, 40);
    Session *s = editor_session(&ed);
    edit_layer_new(&ed);
    s = editor_session(&ed);
    const int index = s->doc->active;
    PxLayer *l = &s->doc->layers[index];
    px_raster_release(l->pixels);
    l->pixels = px_raster_new(20, 20);
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 20; ++x) set(l->pixels, x, y, 0, 255);
    l->x = -10;
    l->y = 10;
    session_commit(s, "Colocar");
    CHECK(edit_liquify_begin(&ed));
    const PxRect area = edit_liquify_area(&ed);
    CHECK(area.x == -10 && area.y == 0 && area.w == 50 && area.h == 40);
    CHECK(edit_liquify_stroke(&ed, PX_LIQUIFY_PUSH, &(PxLiquifyBrush){30.0f, 1.0f, 0.5f}, 6, 20, 22, 20, NULL));
    CHECK(edit_liquify_end(&ed, true));
    s = editor_session(&ed);
    l = &s->doc->layers[index];
    CHECK(l->x == -10 && l->y == 0 && l->pixels->width == 50 && l->pixels->height == 40);
    /* conteúdo empurrado para a direita, além da borda original (x = 10 no documento) */
    CHECK(px_raster_at(l->pixels, 10 + 12, 20)[3] > 0);
    edit_undo(&ed);
    s = editor_session(&ed);
    l = &s->doc->layers[index];
    CHECK(l->x == -10 && l->y == 10 && l->pixels->width == 20);
    editor_free(&ed);
}

int main(void) {
    run_test("liquefazer: campo nulo e entradas inválidas", test_identity_and_validation);
    run_test("liquefazer: empurrar, reconstruir, contrair, inflar, girar", test_tools_move_content);
    run_test("liquefazer: alfa nas bordas", test_alpha_edges);
    run_test("liquefazer: prévia, cancelar, confirmar, seleção e bloqueio", test_editor);
    run_test("liquefazer: camada deslocada", test_editor_offset_layer);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
