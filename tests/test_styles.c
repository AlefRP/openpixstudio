/*
 * test_styles.c — estilos de camada (especificacao/23): números e validação,
 * cada efeito sobre um quadrado, Mesclar se, máscara, grupo e base de recorte,
 * composição por região igual à do documento inteiro, rasterizar e mesclar,
 * histórico com prévia e o .opx versão 7.
 *
 * `ctest -R openpixstudio_style_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "core/px_style.h"
#include "editor/edit_ops.h"
#include "editor/edit_style.h"
#include "io/px_opx.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

#define SIZE 48
#define SQ0 16 /* quadrado opaco de 16..31 */
#define SQ1 32

/* Documento transparente com uma camada: quadrado da cor `c`. Devolve o índice dela. */
static PxDocument *square_doc(PxColor8 c, int *index) {
    PxDocument *d = px_doc_new(SIZE, SIZE, px_rgba(0, 0, 0, 0));
    PxRaster *r = px_raster_new(SIZE, SIZE);
    for (int y = SQ0; y < SQ1; ++y)
        for (int x = SQ0; x < SQ1; ++x) memcpy(px_raster_at(r, x, y), &c, 4);
    *index = px_doc_add_layer_with_pixels(d, r, 0, 0, "Quadrado");
    return d;
}

static PxStyleFx *enable(PxLayerStyle *s, PxStyleKind kind) {
    s->fx[kind].enabled = true;
    return &s->fx[kind];
}

static const uint8_t *px(const PxRaster *r, int x, int y) { return px_raster_at(r, x, y); }

/* ---------------------------------------------------------------------------
 * Números
 * ------------------------------------------------------------------------- */

static void test_values_and_validation(void) {
    PxLayerStyle s;
    px_style_init(&s);
    CHECK(!px_style_active(&s) && px_style_reach(&s) == 0 && !px_style_active(NULL));
    enable(&s, PX_STYLE_DROP_SHADOW)->distance = 12;
    CHECK(px_style_active(&s) && px_style_reach(&s) >= 12 + 5);
    s.fx[PX_STYLE_BEVEL].variant = PX_BEVEL_PILLOW;
    s.blend_if[1][0] = 10;
    s.blend_if[1][1] = 40;
    float v[PX_STYLE_VALUES];
    px_style_to_values(&s, v);
    PxLayerStyle back;
    CHECK(px_style_from_values(&back, v, PX_STYLE_VALUES) && px_style_equal(&s, &back));
    CHECK(!px_style_from_values(&back, v, PX_STYLE_VALUES - 1)); /* faltam números */

    float bad[PX_STYLE_VALUES];
    memcpy(bad, v, sizeof bad);
    bad[0] = NAN;
    CHECK(!px_style_from_values(&back, bad, PX_STYLE_VALUES));
    memcpy(bad, v, sizeof bad);
    bad[5] = 50; /* preto de 50 até 40: faixa invertida */
    bad[6] = 40;
    CHECK(!px_style_from_values(&back, bad, PX_STYLE_VALUES));
    memcpy(bad, v, sizeof bad);
    bad[PX_STYLE_HEAD_VALUES + PX_STYLE_BEVEL * PX_STYLE_FX_VALUES + 13] = 4; /* variante inexistente */
    CHECK(!px_style_from_values(&back, bad, PX_STYLE_VALUES));
    memcpy(bad, v, sizeof bad);
    bad[PX_STYLE_HEAD_VALUES + 1] = 99; /* modo de mesclagem inexistente */
    CHECK(!px_style_from_values(&back, bad, PX_STYLE_VALUES));
    PxLayerStyle untouched = back;
    CHECK(!px_style_from_values(&back, bad, PX_STYLE_VALUES) && px_style_equal(&back, &untouched));

    /* transformada de distância */
    uint8_t inside[25] = {0};
    inside[12] = 1; /* centro de 5 × 5 */
    float dist[25];
    px_distance_transform(inside, 5, 5, 100.0f, dist);
    CHECK(dist[12] == 0.0f && fabsf(dist[13] - 1.0f) < 1e-5f && fabsf(dist[0] - sqrtf(8.0f)) < 1e-4f);
    px_distance_transform(inside, 5, 5, 1.5f, dist);
    CHECK(dist[0] == 1.5f); /* limitada ao teto */
}

/* ---------------------------------------------------------------------------
 * Efeitos
 * ------------------------------------------------------------------------- */

static PxRaster *render(PxColor8 c, const PxLayerStyle *s) {
    int index;
    PxDocument *d = square_doc(c, &index);
    px_doc_set_style(d, index, s);
    PxRaster *out = px_composite(d);
    px_doc_free(d);
    return out;
}

static void test_shadow_glow_and_overlays(void) {
    PxLayerStyle s;
    px_style_init(&s);
    PxStyleFx *fx = enable(&s, PX_STYLE_DROP_SHADOW);
    fx->size = 0;
    fx->opacity = 1;
    fx->blend = PX_BLEND_NORMAL;
    fx->distance = 4;
    fx->angle = 90; /* luz de cima: sombra 4 px para baixo */
    PxRaster *r = render(px_rgba(255, 255, 255, 255), &s);
    CHECK(px(r, 20, SQ1 + 2)[3] == 255 && px(r, 20, SQ1 + 2)[0] == 0); /* sombra preta embaixo */
    CHECK(px(r, 20, SQ0 - 2)[3] == 0);                                 /* nada em cima */
    CHECK(px(r, 20, 20)[0] == 255);                                    /* o quadrado continua branco */
    px_raster_release(r);

    /* preenchimento 0: sombra recortada pela forma (knockout) e corpo invisível */
    s.fill_opacity = 0.0f;
    r = render(px_rgba(255, 255, 255, 255), &s);
    CHECK(px(r, 20, 20)[3] == 0 && px(r, 20, SQ1 + 2)[3] == 255);
    px_raster_release(r);

    /* sobreposição de cor com preenchimento 0: a cor aparece com o alfa da forma */
    px_style_init(&s);
    s.fill_opacity = 0.0f;
    enable(&s, PX_STYLE_COLOR_OVERLAY);
    r = render(px_rgba(255, 255, 255, 255), &s);
    CHECK(px(r, 20, 20)[0] == 255 && px(r, 20, 20)[1] == 0 && px(r, 20, 20)[3] == 255);
    CHECK(px(r, 5, 5)[3] == 0);
    px_raster_release(r);

    /* brilho externo: cai com a distância, nada dentro muda */
    px_style_init(&s);
    fx = enable(&s, PX_STYLE_OUTER_GLOW);
    fx->size = 9;
    fx->blend = PX_BLEND_NORMAL;
    fx->opacity = 1;
    r = render(px_rgba(0, 0, 255, 255), &s);
    int near = px(r, SQ1 + 1, 24)[3], far = px(r, SQ1 + 6, 24)[3];
    CHECK(near > far && far > 0 && px(r, SQ1 + 14, 24)[3] == 0);
    CHECK(px(r, 24, 24)[2] == 255 && px(r, 24, 24)[0] == 0);
    px_raster_release(r);

    /* degradê linear da esquerda (preto) para a direita (branco) */
    px_style_init(&s);
    fx = enable(&s, PX_STYLE_GRADIENT_OVERLAY);
    fx->angle = 0;
    r = render(px_rgba(255, 0, 0, 255), &s);
    CHECK(px(r, SQ0, 24)[0] < 30 && px(r, SQ1 - 1, 24)[0] > 225 && px(r, SQ0, 24)[1] == px(r, SQ0, 24)[0]);
    px_raster_release(r);
}

static void test_stroke_and_inner_effects(void) {
    PxLayerStyle s;
    px_style_init(&s);
    PxStyleFx *fx = enable(&s, PX_STYLE_STROKE);
    fx->color = px_rgba(0, 0, 255, 255);
    fx->size = 3;
    PxRaster *r = render(px_rgba(255, 255, 255, 255), &s);
    CHECK(px(r, SQ0 - 2, 24)[2] == 255 && px(r, SQ0 - 2, 24)[3] == 255); /* fora, a 2 px */
    CHECK(px(r, SQ0 - 5, 24)[3] == 0);                                   /* fora do traçado */
    CHECK(px(r, SQ0, 24)[0] == 255);                                     /* dentro: branco */
    px_raster_release(r);

    fx->variant = PX_STYLE_STROKE_INSIDE;
    r = render(px_rgba(255, 255, 255, 255), &s);
    CHECK(px(r, SQ0 + 1, 24)[0] == 0 && px(r, SQ0 + 1, 24)[2] == 255);
    CHECK(px(r, 24, 24)[0] == 255 && px(r, SQ0 - 1, 24)[3] == 0);
    px_raster_release(r);

    /* sombra e brilho internos: mudam perto da borda, não no centro nem fora */
    px_style_init(&s);
    fx = enable(&s, PX_STYLE_INNER_SHADOW);
    fx->opacity = 1;
    fx->angle = 90; /* luz de cima: sombra na borda de cima, por dentro */
    r = render(px_rgba(255, 255, 255, 255), &s);
    CHECK(px(r, 24, SQ0 + 1)[0] < 200 && px(r, 24, 28)[0] == 255 && px(r, 24, SQ1 - 1)[0] == 255);
    CHECK(px(r, 24, SQ0 - 3)[3] == 0);
    px_raster_release(r);

    px_style_init(&s);
    fx = enable(&s, PX_STYLE_INNER_GLOW);
    fx->blend = PX_BLEND_NORMAL;
    fx->opacity = 1;
    fx->color = px_rgba(255, 0, 0, 255);
    r = render(px_rgba(0, 0, 0, 255), &s);
    CHECK(px(r, SQ0, 24)[0] > 100 && px(r, 24, 24)[0] < 5 && px(r, SQ0 - 1, 24)[3] == 0);
    px_raster_release(r);

    /* chanfro interno: luz em cima/à esquerda, sombra embaixo/à direita, centro igual */
    px_style_init(&s);
    fx = enable(&s, PX_STYLE_BEVEL);
    fx->angle = 135;
    r = render(px_rgba(128, 128, 128, 255), &s);
    CHECK(px(r, SQ0 + 1, 24)[0] > 140 && px(r, SQ1 - 2, 24)[0] < 116);
    CHECK(abs(px(r, 24, 24)[0] - 128) <= 4 && px(r, SQ0 - 1, 24)[3] == 0); /* centro quase plano (16 px de lado) */
    px_raster_release(r);

    /* cetim e chanfro externo: rodam, ficam na forma / fora dela */
    px_style_init(&s);
    enable(&s, PX_STYLE_SATIN);
    r = render(px_rgba(200, 200, 200, 255), &s);
    CHECK(px(r, 5, 5)[3] == 0);
    px_raster_release(r);
    px_style_init(&s);
    fx = enable(&s, PX_STYLE_BEVEL);
    fx->variant = PX_BEVEL_OUTER;
    fx->blend = PX_BLEND_NORMAL;
    fx->blend2 = PX_BLEND_NORMAL;
    r = render(px_rgba(128, 128, 128, 255), &s);
    CHECK(abs(px(r, 24, 24)[0] - 128) <= 1 && (px(r, SQ0 - 2, 24)[3] > 0 || px(r, SQ1 + 1, 24)[3] > 0));
    px_raster_release(r);
}

static void test_blend_if_and_mask(void) {
    /* Mesclar se: pixels claros desta camada somem */
    int index;
    PxDocument *d = square_doc(px_rgba(255, 255, 255, 255), &index);
    PxLayerStyle s;
    px_style_init(&s);
    s.blend_if[0][2] = 100;
    s.blend_if[0][3] = 100;
    px_doc_set_style(d, index, &s);
    PxRaster *r = px_composite(d);
    CHECK(px(r, 24, 24)[3] == 0);
    px_raster_release(r);
    px_doc_free(d);

    /* máscara de camada: os efeitos seguem a forma mascarada */
    d = square_doc(px_rgba(255, 255, 255, 255), &index);
    PxLayer *l = &d->layers[index];
    l->mask = px_mask_new(SIZE, SIZE);
    l->mask_enabled = true;
    px_mask_fill_rect(l->mask, px_rect(0, 0, 24, SIZE)); /* só a metade esquerda aparece */
    px_style_init(&s);
    PxStyleFx *fx = enable(&s, PX_STYLE_STROKE);
    fx->color = px_rgba(255, 0, 0, 255);
    fx->size = 2;
    px_doc_set_style(d, index, &s);
    r = px_composite(d);
    CHECK(px(r, 24, 24)[0] == 255 && px(r, 24, 24)[1] == 0); /* traçado na borda nova da máscara */
    CHECK(px(r, 30, 24)[3] == 0);
    px_raster_release(r);
    px_doc_free(d);
}

static void test_group_and_clip_base(void) {
    /* grupo com traçado: o traçado sai da forma composta do grupo */
    int index;
    PxDocument *d = square_doc(px_rgba(255, 255, 255, 255), &index);
    int group = px_doc_group_layer(d, index);
    CHECK(group >= 0);
    PxLayerStyle s;
    px_style_init(&s);
    PxStyleFx *fx = enable(&s, PX_STYLE_STROKE);
    fx->color = px_rgba(0, 255, 0, 255);
    CHECK(px_doc_set_style(d, group, &s));
    PxRaster *r = px_composite(d);
    CHECK(px(r, SQ0 - 2, 24)[1] == 255 && px(r, SQ0 - 2, 24)[0] == 0);
    px_raster_release(r);
    px_doc_free(d);

    /* base de recorte com sombra: a recortada pinta só a forma, a sombra fica de fora */
    d = square_doc(px_rgba(255, 255, 255, 255), &index);
    px_style_init(&s);
    fx = enable(&s, PX_STYLE_DROP_SHADOW);
    fx->size = 0;
    fx->opacity = 1;
    fx->angle = 90;
    fx->distance = 4;
    fx->blend = PX_BLEND_NORMAL;
    px_doc_set_style(d, index, &s);
    int red = px_doc_add_layer_with_pixels(d, px_raster_new_filled(SIZE, SIZE, px_rgba(255, 0, 0, 255)), 0, 0, "Vermelha");
    d->layers[red].clipped = true;
    r = px_composite(d);
    CHECK(px(r, 24, 24)[0] == 255 && px(r, 24, 24)[1] == 0);                       /* recortada na forma */
    CHECK(px(r, 24, SQ1 + 2)[0] == 0 && px(r, 24, SQ1 + 2)[3] == 255);              /* sombra continua preta */
    CHECK(px(r, 5, 5)[3] == 0);
    px_raster_release(r);
    px_doc_free(d);

    /* camada de ajuste não aceita estilo */
    d = px_doc_new(8, 8, px_rgba(255, 255, 255, 255));
    PxEffect fxadj;
    px_effect_init(&fxadj, PX_FX_INVERT);
    int adj = px_doc_add_adjustment(d, &fxadj);
    CHECK(!px_doc_set_style(d, adj, &s));
    px_doc_free(d);
}

/* Região = recorte do documento inteiro, com estilos de alcance grande. */
static void test_regions_match_full(void) {
    int index;
    PxDocument *d = square_doc(px_rgba(40, 160, 220, 255), &index);
    px_doc_add_layer_with_pixels(d, px_raster_new_filled(SIZE, SIZE, px_rgba(250, 240, 200, 255)), 0, 0, "Fundo");
    px_doc_move_layer(d, d->layer_count - 1, 0);
    index = d->layer_count - 1;
    PxLayerStyle s;
    px_style_init(&s);
    enable(&s, PX_STYLE_DROP_SHADOW)->distance = 7;
    enable(&s, PX_STYLE_OUTER_GLOW)->size = 6;
    enable(&s, PX_STYLE_BEVEL)->variant = PX_BEVEL_EMBOSS;
    enable(&s, PX_STYLE_STROKE)->variant = PX_STYLE_STROKE_CENTER;
    enable(&s, PX_STYLE_SATIN);
    enable(&s, PX_STYLE_INNER_SHADOW);
    s.fill_opacity = 0.6f;
    CHECK(px_doc_set_style(d, index, &s));
    PxRaster *full = px_composite(d);
    const PxRect regions[] = {px_rect(0, 0, 13, 9), px_rect(20, 27, 5, 11), px_rect(30, 30, 18, 18), px_rect(14, 14, 1, 1)};
    int worst = 0;
    for (size_t k = 0; k < PX_ARRAY_LEN(regions); ++k) {
        PxRect g = regions[k];
        uint8_t *out = malloc((size_t)g.w * g.h * 4u);
        px_composite_region(d, g, out, (size_t)g.w * 4u);
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w * 4; ++x)
                worst = px_maxi(worst, abs((int)out[(size_t)y * g.w * 4 + x] - (int)px(full, g.x, g.y + y)[x]));
        free(out);
    }
    CHECK(worst <= 1);
    px_raster_release(full);
    px_doc_free(d);
}

static void test_bake_and_merge(void) {
    int index;
    PxDocument *d = square_doc(px_rgba(255, 255, 255, 255), &index);
    PxLayerStyle s;
    px_style_init(&s);
    PxStyleFx *fx = enable(&s, PX_STYLE_DROP_SHADOW);
    fx->blend = PX_BLEND_NORMAL; /* sobre transparente, rasterizar dá o mesmo */
    fx = enable(&s, PX_STYLE_STROKE);
    fx->color = px_rgba(255, 0, 0, 255);
    px_doc_set_style(d, index, &s);
    PxRaster *before = px_composite(d);
    CHECK(px_doc_bake_style(d, index));
    CHECK(d->layers[index].style == NULL && d->layers[index].kind == PX_LAYER_RASTER);
    PxRaster *after = px_composite(d);
    int worst = 0;
    for (size_t i = 0; i < px_raster_bytes(before); ++i) worst = px_maxi(worst, abs(before->data[i] - after->data[i]));
    CHECK(worst <= 1);
    CHECK(!px_doc_bake_style(d, index)); /* nada mais a rasterizar */
    px_raster_release(before);
    px_raster_release(after);

    /* mesclar abaixo com estilo: o resultado é o que se via */
    px_doc_set_style(d, index, &s);
    before = px_composite(d);
    CHECK(px_doc_merge_down(d, index));
    after = px_composite(d);
    worst = 0;
    for (size_t i = 0; i < px_raster_bytes(before); ++i) worst = px_maxi(worst, abs(before->data[i] - after->data[i]));
    CHECK(worst <= 1);
    px_raster_release(before);
    px_raster_release(after);
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Editor e arquivo
 * ------------------------------------------------------------------------- */

static void test_editor_history_and_preview(void) {
    Editor ed;
    editor_init(&ed, NULL);
    editor_new_document(&ed, 32, 32, px_rgba(255, 255, 255, 255), 72);
    Session *se = editor_session(&ed);
    int states = se->history.count;
    PxLayerStyle s;
    px_style_init(&s);
    enable(&s, PX_STYLE_STROKE);
    CHECK(edit_layer_style_set(&ed, 0, &s));
    CHECK(se->history.count == states + 1 && px_style_active(se->doc->layers[0].style));
    CHECK(!edit_layer_style_set(&ed, 0, &s)); /* nada muda: nada se grava */
    edit_undo(&ed);
    se = editor_session(&ed);
    CHECK(se->doc->layers[0].style == NULL);

    /* prévia: várias mudanças, Cancelar volta, OK grava um estado só */
    states = se->history.count;
    int current = se->history.current;
    CHECK(edit_layer_style_preview(&ed, 0, &s));
    enable(&s, PX_STYLE_DROP_SHADOW);
    CHECK(edit_layer_style_preview(&ed, 0, &s));
    CHECK(px_style_active(se->doc->layers[0].style) && se->history.current == current);
    CHECK(edit_layer_style_end(&ed, false));
    CHECK(se->doc->layers[0].style == NULL && se->history.current == current);
    CHECK(edit_layer_style_preview(&ed, 0, &s));
    CHECK(edit_layer_style_end(&ed, true));
    CHECK(se->history.current == current + 1 && px_style_equal(se->doc->layers[0].style, &s));
    (void)states;

    /* rasterizar: um estado; camada bloqueada recusa */
    CHECK(edit_layer_style_bake(&ed, 0));
    CHECK(se->doc->layers[0].style == NULL);
    se->doc->layers[0].locked = true;
    CHECK(!edit_layer_style_set(&ed, 0, &s));
    editor_free(&ed);
}

static void test_apx_version_7(void) {
    int index;
    PxDocument *d = square_doc(px_rgba(10, 20, 30, 255), &index);
    uint8_t *data = NULL;
    size_t size = 0;
    CHECK(px_opx_encode(d, &data, &size) && data[4] < 7); /* sem estilo: versão antiga */
    free(data);
    PxLayerStyle s;
    px_style_init(&s);
    enable(&s, PX_STYLE_INNER_GLOW)->variant = PX_GLOW_CENTER;
    enable(&s, PX_STYLE_GRADIENT_OVERLAY)->variant = PX_STYLE_GRAD_DIAMOND;
    s.fill_opacity = 0.25f;
    s.blend_if[1][2] = 200;
    px_doc_set_style(d, index, &s);
    CHECK(px_opx_encode(d, &data, &size) && data[4] == 7);
    char err[256] = "";
    PxDocument *r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r && r->layers[index].style && px_style_equal(r->layers[index].style, &s));
    CHECK(r && r->layers[0].style == NULL);
    if (r) px_doc_free(r);
    for (size_t cut = 0; cut < size; cut += 5) {
        PxDocument *bad = px_opx_decode(data, cut, err, sizeof err);
        CHECK(bad == NULL);
        if (bad) px_doc_free(bad);
    }
    free(data);
    px_doc_free(d);
}

int main(void) {
    run_test("estilo: números, validação e distância", test_values_and_validation);
    run_test("estilo: sombra, brilho e sobreposições", test_shadow_glow_and_overlays);
    run_test("estilo: traçado, efeitos internos e chanfro", test_stroke_and_inner_effects);
    run_test("estilo: Mesclar se e máscara de camada", test_blend_if_and_mask);
    run_test("estilo: grupo e base de recorte", test_group_and_clip_base);
    run_test("estilo: região igual ao documento inteiro", test_regions_match_full);
    run_test("estilo: rasterizar e mesclar abaixo", test_bake_and_merge);
    run_test("estilo: histórico e prévia no editor", test_editor_history_and_preview);
    run_test("estilo: .opx versão 7", test_apx_version_7);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
