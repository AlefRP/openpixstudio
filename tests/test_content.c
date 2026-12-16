/*
 * test_content.c — preencher e escalar pelo conteúdo (especificacao/24): textura
 * periódica e degradê refeitos no buraco, pixels de fora intocados, origem
 * restrita, determinismo, costuras que poupam o que tem detalhe ou está
 * protegido, aumento, e as operações do editor com histórico.
 *
 * `ctest -R openpixstudio_content_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_content.h"
#include "core/px_refine.h"
#include "editor/edit_content.h"
#include "editor/edit_ops.h"
#include "editor/edit_refine.h"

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

/* Erro médio (0..255) entre a e b dentro do retângulo, só no canal 0. */
static double mean_error(const PxRaster *a, const PxRaster *b, PxRect r) {
    double sum = 0.0;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) sum += abs(px_raster_at(a, x, y)[0] - px_raster_at(b, x, y)[0]);
    return sum / ((double)r.w * r.h);
}

static uint8_t *hole_rect(int w, int h, PxRect r) {
    uint8_t *hole = calloc((size_t)w * h, 1);
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) hole[(size_t)y * w + x] = 1;
    return hole;
}

static void test_inpaint_texture_and_gradient(void) {
    const int w = 96, h = 64;
    PxRaster *truth = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) set(truth, x, y, (x / 4) % 2 ? 230 : 20, 255); /* listras de 4 px */
    PxRect r = px_rect(40, 24, 16, 16);
    uint8_t *hole = hole_rect(w, h, r);
    PxRaster *img = px_raster_clone(truth);
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) set(img, x, y, 255, 0); /* o buraco não carrega nada */
    CHECK(px_inpaint(img, hole, NULL, 1));
    double err = mean_error(img, truth, r);
    CHECK(err < 25.0);
    printf("    listras: erro médio %.1f\n", err);
    int alpha_ok = 1;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) alpha_ok &= px_raster_at(img, x, y)[3] == 255;
    CHECK(alpha_ok);
    CHECK(mean_error(img, truth, px_rect(0, 0, w, r.y)) == 0.0); /* fora do buraco: igual */

    /* determinismo */
    PxRaster *again = px_raster_clone(truth);
    CHECK(px_inpaint(again, hole, NULL, 1));
    CHECK(memcmp(again->data, img->data, px_raster_bytes(img)) == 0);
    px_raster_release(again);
    px_raster_release(img);

    /* degradê horizontal: o buraco segue a rampa */
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) set(truth, x, y, x * 255 / (w - 1), 255);
    img = px_raster_clone(truth);
    CHECK(px_inpaint(img, hole, NULL, 7));
    err = mean_error(img, truth, r);
    CHECK(err < 20.0);
    printf("    degradê: erro médio %.1f\n", err);
    px_raster_release(img);
    free(hole);
    px_raster_release(truth);
}

static void test_inpaint_source_and_refusals(void) {
    const int w = 80, h = 48;
    PxRaster *img = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(img, x, y);
            p[0] = x < 40 ? 255 : 0;
            p[1] = 0;
            p[2] = x < 40 ? 0 : 255;
            p[3] = 255;
        }
    PxRect r = px_rect(56, 16, 12, 12); /* no azul */
    uint8_t *hole = hole_rect(w, h, r);
    uint8_t *source = calloc((size_t)w * h, 1);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < 32; ++x) source[(size_t)y * w + x] = 1; /* só o vermelho serve de origem */
    CHECK(px_inpaint(img, hole, source, 3));
    CHECK(px_raster_at(img, 62, 22)[0] == 255 && px_raster_at(img, 62, 22)[2] == 0);
    free(source);

    /* buraco em tudo: sem origem, nada muda */
    PxRaster *before = px_raster_clone(img);
    memset(hole, 1, (size_t)w * h);
    CHECK(!px_inpaint(img, hole, NULL, 1));
    CHECK(memcmp(before->data, img->data, px_raster_bytes(img)) == 0);
    memset(hole, 0, (size_t)w * h);
    CHECK(!px_inpaint(img, hole, NULL, 1)); /* buraco vazio */
    px_raster_release(before);
    free(hole);
    px_raster_release(img);

    /* transparente em volta: o buraco fica transparente */
    img = px_raster_new(40, 40);
    hole = hole_rect(40, 40, px_rect(15, 15, 8, 8));
    CHECK(px_inpaint(img, hole, NULL, 1) && px_raster_at(img, 18, 18)[3] == 0);
    free(hole);
    px_raster_release(img);
}

/* Imagem: metade esquerda com detalhe (xadrez 2 px), metade direita lisa. */
static PxRaster *half_detail(int w, int h) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) set(r, x, y, x < w / 2 ? (((x / 2) + (y / 2)) % 2 ? 0 : 255) : 128, 255);
    return r;
}

static int count_flat(const PxRaster *r) {
    int n = 0;
    for (int y = 0; y < r->height; ++y)
        for (int x = 0; x < r->width; ++x) n += px_raster_at(r, x, y)[0] == 128;
    return n;
}

static void test_seam_carving(void) {
    PxRaster *src = half_detail(60, 30);
    const int checker = 30 * 30;
    PxRaster *narrow = px_seam_carve(src, 40, 30, NULL);
    CHECK(narrow && narrow->width == 40 && narrow->height == 30);
    CHECK(narrow && 40 * 30 - count_flat(narrow) == checker); /* o xadrez ficou inteiro */
    px_raster_release(narrow);

    /* protegendo a parte lisa, as costuras passam pelo xadrez */
    uint8_t *protect = calloc(60 * 30, 1);
    for (int y = 0; y < 30; ++y)
        for (int x = 30; x < 60; ++x) protect[y * 60 + x] = 255;
    narrow = px_seam_carve(src, 40, 30, protect);
    CHECK(narrow && count_flat(narrow) == 30 * 30);
    px_raster_release(narrow);
    free(protect);

    /* altura e aumento */
    PxRaster *tall = px_seam_carve(src, 60, 45, NULL);
    CHECK(tall && tall->width == 60 && tall->height == 45);
    px_raster_release(tall);
    PxRaster *wide = px_seam_carve(src, 90, 20, NULL);
    CHECK(wide && wide->width == 90 && wide->height == 20);
    CHECK(wide && count_flat(wide) > 30 * 20); /* a parte lisa cresceu */
    px_raster_release(wide);
    CHECK(px_seam_carve(src, 121, 30, NULL) == NULL && px_seam_carve(src, 0, 30, NULL) == NULL);
    PxRaster *same = px_seam_carve(src, 60, 30, NULL);
    CHECK(same && memcmp(same->data, src->data, px_raster_bytes(src)) == 0);
    px_raster_release(same);
    PxRaster *one = px_seam_carve(src, 1, 1, NULL);
    CHECK(one && one->width == 1 && one->height == 1);
    px_raster_release(one);
    px_raster_release(src);
}

static void setup(Editor *ed, int w, int h) {
    editor_init(ed, NULL);
    editor_new_document(ed, w, h, px_rgba(255, 255, 255, 255), 72);
}

static void test_editor_operations(void) {
    Editor ed;
    setup(&ed, 64, 48);
    Session *s = editor_session(&ed);
    CHECK(px_doc_prepare_layer_edit(s->doc, 0)); /* cópia na escrita: o estado "Novo" fica intacto */
    PxLayer *l = &s->doc->layers[0];
    for (int y = 0; y < 48; ++y)
        for (int x = 0; x < 64; ++x) set(l->pixels, x, y, (x / 4) % 2 ? 230 : 20, 255);
    session_commit(s, "Listras");
    CHECK(!edit_content_aware_fill(&ed)); /* sem seleção */
    PxMask *m = px_mask_new(64, 48);
    px_mask_fill_rect(m, px_rect(24, 16, 12, 12));
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    session_commit(s, "Selecionar");
    const int current = s->history.current;
    PxRaster *before = px_raster_clone(s->doc->layers[0].pixels);
    CHECK(edit_content_aware_fill(&ed));
    CHECK(s->history.current == current + 1);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Preencher sensível ao conteúdo") == 0);
    edit_undo(&ed);
    s = editor_session(&ed);
    CHECK(memcmp(before->data, s->doc->layers[0].pixels->data, px_raster_bytes(before)) == 0);
    px_raster_release(before);
    s->doc->layers[0].locked = true;
    CHECK(!edit_content_aware_fill(&ed));
    s->doc->layers[0].locked = false;

    /* escala: o conteúdo (a camada toda) fica 48 × 48, centrado */
    CHECK(edit_content_aware_scale(&ed, 48, 48, false));
    s = editor_session(&ed);
    l = &s->doc->layers[0];
    CHECK(l->pixels->width == 48 && l->pixels->height == 48 && l->x == 8 && l->y == 0);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Escala sensível ao conteúdo") == 0);
    CHECK(!edit_content_aware_scale(&ed, 200, 48, false)); /* mais que o dobro */
    edit_undo(&ed);
    s = editor_session(&ed);
    CHECK(s->doc->layers[0].pixels->width == 64);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Refinar seleção
 * ------------------------------------------------------------------------- */

static int count_on(const PxMask *m, int threshold) {
    int n = 0;
    for (int i = 0; i < m->width * m->height; ++i) n += m->data[i] >= threshold;
    return n;
}

static void test_refine_core(void) {
    /* imagem: disco claro de raio 14 em fundo escuro; seleção: quadrado grosseiro em volta */
    const int w = 64, h = 64;
    PxRaster *img = px_raster_new(w, h);
    PxMask *sel = px_mask_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float d = hypotf(x - 32.0f, y - 32.0f);
            set(img, x, y, d <= 14.0f ? 230 : 25, 255);
        }
    px_mask_fill_rect(sel, px_rect(20, 20, 25, 25)); /* 20..44: corta o disco nas pontas e sobra nos cantos */
    PxRefineOptions o;
    px_refine_defaults(&o);
    CHECK(px_refine_valid(&o));
    PxMask *same = px_mask_refine(sel, img, &o);
    CHECK(same && memcmp(same->data, sel->data, (size_t)w * h) == 0); /* tudo zero: nada muda */
    px_mask_release(same);
    o.radius = 8;
    PxMask *r = px_mask_refine(sel, img, &o);
    CHECK(r != NULL);
    if (r) {
        CHECK(px_mask_get(r, 22, 22) < 100);   /* canto do quadrado, fora do disco: sai */
        CHECK(px_mask_get(r, 32, 32) == 255); /* centro continua */
        CHECK(px_mask_get(r, 32, 5) == 0);    /* longe da borda: como estava */
        px_mask_release(r);
    }
    o.radius = 0;
    o.shift = 3;
    r = px_mask_refine(sel, img, &o);
    CHECK(r && count_on(r, 128) > count_on(sel, 128) && px_mask_get(r, 18, 30) == 255);
    px_mask_release(r);
    o.shift = -3;
    r = px_mask_refine(sel, img, &o);
    CHECK(r && px_mask_get(r, 21, 30) == 0 && px_mask_get(r, 24, 30) == 255);
    px_mask_release(r);
    o.shift = 0;
    o.feather = 6;
    r = px_mask_refine(sel, img, &o);
    CHECK(r && px_mask_get(r, 20, 32) > 60 && px_mask_get(r, 20, 32) < 200); /* borda macia */
    o.contrast = 100;
    PxMask *hard = px_mask_refine(sel, img, &o);
    CHECK(hard && (px_mask_get(hard, 20, 32) == 0 || px_mask_get(hard, 20, 32) == 255));
    px_mask_release(r);
    px_mask_release(hard);
    o.feather = NAN;
    CHECK(!px_refine_valid(&o) && px_mask_refine(sel, img, &o) == NULL);
    px_mask_release(sel);
    px_raster_release(img);
}

static void test_refine_editor(void) {
    Editor ed;
    setup(&ed, 48, 48);
    Session *s = editor_session(&ed);
    PxRefineOptions o;
    px_refine_defaults(&o);
    o.feather = 4;
    CHECK(!edit_refine_preview(&ed, &o, false, EDIT_REFINE_VIEW_ANTS)); /* sem seleção */
    PxMask *m = px_mask_new(48, 48);
    px_mask_fill_rect(m, px_rect(12, 12, 24, 24));
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    session_commit(s, "Selecionar"); /* a seleção entra no histórico, como pelas ferramentas */
    const int current = s->history.current;
    PxMask *original = px_mask_retain(s->doc->selection);
    CHECK(edit_refine_preview(&ed, &o, false, EDIT_REFINE_VIEW_BLACK));
    CHECK(s->doc->selection != original && s->history.current == current);
    o.feather = 8;
    CHECK(edit_refine_preview(&ed, &o, true, EDIT_REFINE_VIEW_OVERLAY)); /* refaz a partir da original */
    CHECK(edit_refine_end(&ed, false, EDIT_REFINE_SELECTION));
    CHECK(s->doc->selection == original && s->history.current == current);
    px_mask_release(original);

    /* saída como nova camada com máscara: um estado, original oculta, sem seleção */
    CHECK(edit_selection_refine(&ed, &o, false, EDIT_REFINE_NEW_LAYER));
    s = editor_session(&ed);
    CHECK(s->history.current == current + 1 && s->doc->layer_count == 2);
    CHECK(!s->doc->layers[0].visible && s->doc->layers[1].mask && !s->doc->selection);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Refinar seleção") == 0);
    edit_undo(&ed);
    s = editor_session(&ed);
    CHECK(s->doc->layer_count == 1 && s->doc->selection);
    /* saída como seleção */
    CHECK(edit_selection_refine(&ed, &o, false, EDIT_REFINE_SELECTION));
    CHECK(s->doc->selection && px_mask_get(s->doc->selection, 12, 24) > 0 && px_mask_get(s->doc->selection, 12, 24) < 255);
    editor_free(&ed);
}

int main(void) {
    run_test("conteúdo: textura e degradê no buraco", test_inpaint_texture_and_gradient);
    run_test("conteúdo: origem restrita e recusas", test_inpaint_source_and_refusals);
    run_test("conteúdo: costuras, proteção e aumento", test_seam_carving);
    run_test("conteúdo: operações do editor", test_editor_operations);
    run_test("refinar: faixa, deslocar, difusão e contraste", test_refine_core);
    run_test("refinar: prévia, cancelar e saídas no editor", test_refine_editor);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
