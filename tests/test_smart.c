/*
 * test_smart.c — objetos inteligentes (especificacao/32): converter, transformar várias
 * vezes sem perda acumulada (comparando com uma camada comum), máscara junto, operações do
 * documento (reamostrar, girar, espelhar, cortar), substituir conteúdo, rasterizar,
 * recusas (texto, bloqueio, pintura), histórico e o formato .opx (versão 9).
 *
 * `ctest -R openpixstudio_smart_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "core/px_smart.h"
#include "editor/edit_layer_mask.h"
#include "editor/edit_ops.h"
#include "editor/edit_smart.h"
#include "editor/edit_transform.h"
#include "editor/editor.h"
#include "io/px_opx.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

#define CW 40
#define CH 32
#define CX 30
#define CY 24

/* Conteúdo com detalhe fino (xadrez de 1 pixel e degradês): reamostrar uma cópia perde muito. */
static PxRaster *pattern(int w, int h) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(r, x, y);
            p[0] = (uint8_t)((x + y) % 2 ? 250 : 10);
            p[1] = (uint8_t)(x * 6);
            p[2] = (uint8_t)(y * 7);
            p[3] = 255;
        }
    return r;
}

/* Maior diferença por canal entre `content` e o raster da camada no retângulo (lx, ly). */
static int max_diff_at(const PxLayer *l, const PxRaster *content, int lx, int ly) {
    int worst = 0;
    for (int y = 0; y < content->height; ++y)
        for (int x = 0; x < content->width; ++x) {
            const int px = lx + x, py = ly + y;
            if (px < 0 || py < 0 || px >= l->pixels->width || py >= l->pixels->height) return 255;
            const uint8_t *a = px_raster_at(l->pixels, px, py), *b = px_raster_at((PxRaster *)content, x, y);
            for (int c = 0; c < 4; ++c) {
                const int d = abs((int)a[c] - (int)b[c]);
                if (d > worst) worst = d;
            }
        }
    return worst;
}

/* Documento 100 × 80 transparente com o conteúdo em (CX, CY) numa camada do tamanho da tela. */
static Session *setup(Editor *ed) {
    editor_init(ed, NULL);
    editor_new_document(ed, 100, 80, px_rgba(0, 0, 0, 0), 72);
    Session *s = editor_session(ed);
    PxLayer *l = px_doc_active_layer(s->doc);
    px_raster_make_unique(&l->pixels); /* o estado "Novo" do histórico compartilha o raster */
    PxRaster *content = pattern(CW, CH);
    for (int y = 0; y < CH; ++y) memcpy(px_raster_at(l->pixels, CX, CY + y), px_raster_at(content, 0, y), (size_t)CW * 4);
    px_raster_release(content);
    session_commit(s, "Conteúdo");
    return s;
}

static const PxLayer *active(Editor *ed) { return px_doc_active_layer(editor_session(ed)->doc); }

static void test_core(void) {
    PxRaster *content = pattern(CW, CH);
    double quad[8];
    px_smart_rect_quad(3, 4, CW, CH, quad);
    PxSmart *s = px_smart_new(content, quad);
    CHECK(s && s->refs == 1 && s->original == content && content->refcount == 2);
    PxRaster *out = NULL;
    PxRect r;
    CHECK(px_smart_render(s, PX_TRANSFORM_SMOOTH, &out, &r) == PX_TRANSFORM_OK);
    CHECK(r.x == 3 && r.y == 4 && r.w == CW && r.h == CH);
    CHECK(out && memcmp(out->data, content->data, px_raster_bytes(content)) == 0); /* no lugar: cópia exata */
    px_raster_release(out);
    PxSmart *moved = px_smart_transformed(s, (const double[6]){-1, 0, 0, 1, 100, 0});
    CHECK(moved && moved->quad[0] == 97 && moved->quad[2] == 97 - CW && moved->original == content);
    PxSmart *shared = px_smart_retain(s);
    CHECK(shared == s && s->refs == 2);
    px_smart_release(shared);
    double bad[8];
    memcpy(bad, quad, sizeof bad);
    bad[5] = NAN;
    CHECK(px_smart_new(content, bad) == NULL);
    bad[5] = 1e9; /* fora da faixa de coordenadas */
    CHECK(px_smart_new(content, bad) == NULL);
    CHECK(px_smart_new(NULL, quad) == NULL);
    px_smart_release(moved);
    px_smart_release(s);
    CHECK(content->refcount == 1);
    px_smart_release(NULL);
    px_raster_release(content);
}

static void test_convert(void) {
    Editor ed;
    Session *s = setup(&ed);
    const int states = s->history.current;
    const uint64_t before = px_doc_fingerprint(s->doc);
    PxRaster *pixels = px_raster_retain(active(&ed)->pixels);
    CHECK(edit_layer_to_smart(&ed));
    const PxLayer *l = active(&ed);
    CHECK(l->smart && l->pixels == pixels); /* os pixels continuam os mesmos */
    CHECK(l->smart->original->width == CW && l->smart->original->height == CH);
    CHECK(l->smart->quad[0] == CX && l->smart->quad[1] == CY && l->smart->quad[4] == CX + CW && l->smart->quad[5] == CY + CH);
    CHECK(s->history.current == states + 1);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Converter em objeto inteligente") == 0);
    CHECK(px_doc_fingerprint(s->doc) != before);
    CHECK(!px_layer_accepts_pixels(l));
    CHECK(!px_doc_prepare_layer_edit(s->doc, s->doc->active)); /* pintura e efeitos recusam */
    CHECK(!editor_require_unlocked(&ed));
    CHECK(!edit_layer_to_smart(&ed)); /* já é */
    CHECK(s->history.current == states + 1);
    edit_undo(&ed);
    CHECK(!active(&ed)->smart && px_doc_fingerprint(editor_session(&ed)->doc) == before);
    edit_redo(&ed);
    CHECK(active(&ed)->smart != NULL);
    px_raster_release(pixels);
    editor_free(&ed);

    /* recusas: camada vazia, texto e bloqueio */
    Editor empty;
    editor_init(&empty, NULL);
    editor_new_document(&empty, 20, 20, px_rgba(0, 0, 0, 0), 72);
    CHECK(!edit_layer_to_smart(&empty) && empty.message[0]);
    PxLayer *t = px_doc_active_layer(editor_session(&empty)->doc);
    px_layer_set_content(t, px_raster_new_filled(20, 20, px_rgba(1, 2, 3, 255)), NULL, 0, 0);
    px_layer_set_source(t, "{\"text\":\"oi\"}");
    CHECK(!edit_layer_to_smart(&empty));
    px_layer_set_source(t, NULL);
    t->locked = true;
    CHECK(!edit_layer_to_smart(&empty));
    t->locked = false;
    CHECK(edit_layer_to_smart(&empty));
    editor_free(&empty);
}

/* Reduzir a um quarto e voltar: o objeto inteligente volta idêntico; a camada comum, não. */
static void test_no_accumulated_loss(void) {
    PxRaster *content = pattern(CW, CH);
    int smart_diff = -1, plain_diff = -1;
    for (int smart = 1; smart >= 0; --smart) {
        Editor ed;
        Session *s = setup(&ed);
        if (smart) CHECK(edit_layer_to_smart(&ed));
        const int states = s->history.current;
        /* o retângulo da camada (100 × 80 em 0, 0) vai para um quarto do tamanho */
        CHECK(edit_layer_transform_quad(&ed, (const double[8]){0, 0, 25, 0, 25, 20, 0, 20}));
        const PxLayer *l = active(&ed);
        CHECK(s->history.current == states + 1);
        if (smart) { /* conteúdo de 40 × 32 em (30, 24) virou 10 × 8 em (7,5; 6) */
            CHECK(l->x == 7 && l->y == 6 && l->pixels->width == 11 && l->pixels->height == 8);
            CHECK_NEAR(l->smart->quad[0], 0.5, 1e-9);
            CHECK_NEAR(l->smart->quad[4], 10.5, 1e-9);
        }
        /* volta: escala 4 a partir da origem do documento */
        const double x0 = l->x, y0 = l->y, x1 = l->x + l->pixels->width, y1 = l->y + l->pixels->height;
        CHECK(edit_layer_transform_quad(&ed, (const double[8]){4 * x0, 4 * y0, 4 * x1, 4 * y0, 4 * x1, 4 * y1, 4 * x0, 4 * y1}));
        l = active(&ed);
        CHECK(s->history.current == states + 2);
        if (smart) {
            CHECK_NEAR(l->smart->quad[0] + l->x, CX, 1e-9);
            CHECK_NEAR(l->smart->quad[1] + l->y, CY, 1e-9);
            CHECK_NEAR(l->smart->quad[4] + l->x, CX + CW, 1e-9);
            CHECK(l->smart->original->width == CW); /* o original não muda */
            smart_diff = max_diff_at(l, content, CX - l->x, CY - l->y);
        } else {
            plain_diff = max_diff_at(l, content, CX - l->x, CY - l->y);
        }
        editor_free(&ed);
    }
    CHECK(smart_diff == 0);
    CHECK(plain_diff > 60); /* a camada comum perdeu o xadrez */
    px_raster_release(content);
}

static void test_transform_paths(void) {
    PxRaster *content = pattern(CW, CH);
    Editor ed;
    Session *s = setup(&ed);
    CHECK(edit_layer_to_smart(&ed));
    /* escala e rotação em torno do centro (diálogo Transformar) */
    const int states = s->history.current;
    CHECK(edit_layer_transform(&ed, &(PxTransform){1.0, 1.0, 0.0}, 0, 0)); /* identidade: nada */
    CHECK(s->history.current == states);
    CHECK(edit_layer_transform(&ed, &(PxTransform){0.5, 0.5, 30.0}, 3, -2));
    CHECK(s->history.current == states + 1);
    const PxLayer *l = active(&ed);
    CHECK(l->smart != NULL);
    const double *q = l->smart->quad;
    CHECK_NEAR(hypot(q[2] - q[0], q[3] - q[1]), CW * 0.5, 1e-6); /* lados com a escala certa */
    CHECK_NEAR(hypot(q[6] - q[0], q[7] - q[1]), CH * 0.5, 1e-6);
    CHECK_NEAR(atan2(q[3] - q[1], q[2] - q[0]) * 180.0 / 3.14159265358979323846, 30.0, 1e-6);
    CHECK(edit_layer_transform(&ed, &(PxTransform){2.0, 2.0, -30.0}, 0, 0));
    l = active(&ed);
    q = l->smart->quad;
    CHECK_NEAR(q[2] - q[0], CW, 1e-6);
    CHECK_NEAR(q[3] - q[1], 0.0, 1e-6);
    CHECK_NEAR(q[7] - q[1], CH, 1e-6);
    /* de volta ao retângulo em posição inteira: idêntico ao original */
    const double fx = q[0] - floor(q[0] + 0.5), fy = q[1] - floor(q[1] + 0.5);
    if (fabs(fx) < 1e-6 && fabs(fy) < 1e-6)
        CHECK(max_diff_at(l, content, (int)floor(q[0] + 0.5), (int)floor(q[1] + 0.5)) <= 1);
    /* perspectiva por quatro cantos e máscara junto */
    CHECK(edit_layer_mask_add(&ed, PX_MASK_REVEAL_ALL));
    const double x = l->x, y = l->y, w = l->pixels->width, h = l->pixels->height;
    CHECK(edit_layer_transform_quad(&ed, (const double[8]){x + 5, y, x + w - 5, y, x + w, y + h, x, y + h}));
    l = active(&ed);
    CHECK(l->smart && l->mask && l->mask->width == l->pixels->width && l->mask->height == l->pixels->height);
    /* quadrilátero cruzado: recusa sem mudar nada */
    const uint64_t before = px_doc_fingerprint(s->doc);
    const int now = s->history.current;
    CHECK(!edit_layer_transform_quad(&ed, (const double[8]){0, 0, 10, 10, 10, 0, 0, 10}));
    CHECK(px_doc_fingerprint(s->doc) == before && s->history.current == now);
    /* bloqueada: recusa */
    px_doc_active_layer(s->doc)->locked = true;
    CHECK(!edit_layer_transform(&ed, &(PxTransform){2.0, 2.0, 0.0}, 0, 0));
    CHECK(px_doc_fingerprint(s->doc) != before); /* o cadeado conta na impressão */
    px_doc_active_layer(s->doc)->locked = false;
    CHECK(px_doc_fingerprint(s->doc) == before && s->history.current == now);
    /* a prévia não muda o documento */
    PxRaster *preview = edit_layer_transform_quad_preview(&ed, (const double[8]){0, 0, 50, 0, 50, 40, 0, 40});
    CHECK(preview && preview->width == 100 && px_doc_fingerprint(s->doc) == before);
    px_raster_release(preview);
    /* identidade na prévia: a máscara (aqui escondendo tudo) continua valendo */
    CHECK(edit_layer_mask_fill(&ed, 0));
    PxRaster *shown = px_composite(editor_session(&ed)->doc);
    PxRaster *same = edit_layer_transform_preview(&ed, &(PxTransform){1.0, 1.0, 0.0}, 0, 0);
    CHECK(same && shown && memcmp(same->data, shown->data, px_raster_bytes(shown)) == 0);
    px_raster_release(same);
    px_raster_release(shown);
    editor_free(&ed);
    px_raster_release(content);
}

static void test_document_operations(void) {
    PxRaster *content = pattern(CW, CH);
    Editor ed;
    Session *s = setup(&ed);
    CHECK(edit_layer_to_smart(&ed));
    PxDocument *d = s->doc;
    /* reamostrar a imagem a 50% e de volta: gerado do original, sem perda */
    px_doc_resize_image(d, 50, 40, PX_RESAMPLE_BILINEAR);
    PxLayer *l = &d->layers[0];
    CHECK(l->smart && l->pixels->width == CW / 2 && l->x == CX / 2);
    px_doc_resize_image(d, 100, 80, PX_RESAMPLE_BILINEAR);
    l = &d->layers[0];
    CHECK(l->smart && l->x == CX && l->y == CY && l->pixels->width == CW);
    CHECK(max_diff_at(l, content, 0, 0) == 0);
    /* girar 90° e espelhar: pixels e cantos andam juntos (giro exato) */
    px_doc_rotate(d, 1);
    l = &d->layers[0];
    CHECK(l->smart && l->pixels->width == CH && l->pixels->height == CW);
    PxRaster *rendered = NULL;
    PxRect r;
    CHECK(px_smart_render(l->smart, PX_TRANSFORM_SMOOTH, &rendered, &r) == PX_TRANSFORM_OK);
    CHECK(r.x == 0 && r.y == 0 && rendered && memcmp(rendered->data, l->pixels->data, px_raster_bytes(rendered)) == 0);
    px_raster_release(rendered);
    CHECK(px_doc_flip_layer(d, 0, true));
    l = &d->layers[0];
    CHECK(px_smart_render(l->smart, PX_TRANSFORM_SMOOTH, &rendered, &r) == PX_TRANSFORM_OK);
    CHECK(r.x == 0 && rendered && memcmp(rendered->data, l->pixels->data, px_raster_bytes(rendered)) == 0);
    px_raster_release(rendered);
    px_doc_rotate(d, 3);
    px_doc_flip(d, false);
    px_doc_flip(d, false);
    /* cortar a tela: o objeto inteligente guarda o que sai dela */
    l = &d->layers[0];
    const int w = l->pixels->width, x = l->x;
    px_doc_crop(d, px_rect(x + 10, 0, 20, 20));
    l = &d->layers[0];
    CHECK(l->smart && l->pixels->width == w && l->x == -10);
    /* rasterizar: os pixels ficam, o original sai */
    PxRaster *pixels = px_raster_retain(l->pixels);
    CHECK(edit_layer_rasterize(&ed));
    l = &editor_session(&ed)->doc->layers[0];
    CHECK(!l->smart && l->pixels == pixels && px_layer_accepts_pixels(l));
    px_raster_release(pixels);
    editor_free(&ed);
    px_raster_release(content);
}

static void test_duplicate_and_replace(void) {
    Editor ed;
    Session *s = setup(&ed);
    CHECK(edit_layer_to_smart(&ed));
    PxSmart *smart = active(&ed)->smart;
    CHECK(px_doc_duplicate_layer(s->doc, 0) == 1);
    CHECK(s->doc->layers[1].smart == smart && smart->refs >= 3); /* compartilhado (histórico também) */
    s->doc->active = 0;
    /* metade do tamanho: mesmo centro e mesma escala */
    PxRaster *half = pattern(CW / 2, CH / 2);
    const int states = s->history.current;
    CHECK(edit_smart_replace(&ed, half, NULL));
    CHECK(s->history.current == states + 1);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Substituir conteúdo") == 0);
    const PxLayer *l = active(&ed);
    CHECK(l->smart && l->smart->original == half);
    CHECK_NEAR(l->smart->quad[0] + l->x, CX + CW / 4, 1e-9);
    CHECK_NEAR(l->smart->quad[1] + l->y, CY + CH / 4, 1e-9);
    CHECK(l->pixels->width == CW / 2 && l->x == CX + CW / 4);
    CHECK(s->doc->layers[1].smart == smart); /* a cópia não muda */
    /* camada comum: recusa */
    s->doc->active = 1;
    CHECK(edit_layer_rasterize(&ed));
    CHECK(!edit_smart_replace(&ed, half, NULL) && ed.message[0]);
    CHECK(edit_smart_content(&ed) == NULL);
    s->doc->active = 0;
    PxRaster *original = edit_smart_content(&ed);
    CHECK(original == half);
    px_raster_release(original);
    px_raster_release(half);
    editor_free(&ed);
}

static void test_apx(void) {
    Editor ed;
    Session *s = setup(&ed);
    CHECK(edit_layer_to_smart(&ed));
    CHECK(edit_layer_transform(&ed, &(PxTransform){0.75, 0.5, 12.5}, 1, 2));
    uint8_t *data = NULL;
    size_t size = 0;
    CHECK(px_opx_encode(s->doc, &data, &size));
    CHECK(data && size > 8 && data[4] == 9); /* versão 9: objeto inteligente */
    char err[256] = "";
    PxDocument *back = px_opx_decode(data, size, err, sizeof err);
    CHECK(back != NULL);
    if (back) {
        const PxLayer *a = &s->doc->layers[0], *b = &back->layers[0];
        CHECK(b->smart && memcmp(a->smart->quad, b->smart->quad, sizeof a->smart->quad) == 0); /* f64 exato */
        CHECK(b->smart->original->width == CW &&
              memcmp(a->smart->original->data, b->smart->original->data, px_raster_bytes(b->smart->original)) == 0);
        CHECK(px_doc_fingerprint(back) == px_doc_fingerprint(s->doc));
        px_doc_free(back);
    }
    /* truncado no meio do original: arquivo inválido, sem vazar nada */
    CHECK(px_opx_decode(data, size - 40, err, sizeof err) == NULL);
    free(data);
    /* sem objeto inteligente o projeto continua na versão antiga */
    CHECK(edit_layer_rasterize(&ed));
    CHECK(px_opx_encode(editor_session(&ed)->doc, &data, &size));
    CHECK(data && data[4] < 9);
    free(data);
    editor_free(&ed);
}

int main(void) {
    run_test("smart: núcleo (cantos, geração, validação)", test_core);
    run_test("smart: converter, recusas e histórico", test_convert);
    run_test("smart: reduzir e voltar sem perda (camada comum perde)", test_no_accumulated_loss);
    run_test("smart: escala, rotação, perspectiva, máscara e prévia", test_transform_paths);
    run_test("smart: reamostrar, girar, espelhar, cortar e rasterizar", test_document_operations);
    run_test("smart: duplicar e substituir conteúdo", test_duplicate_and_replace);
    run_test("smart: projeto .opx versão 9", test_apx);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
