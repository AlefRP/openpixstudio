#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_blend.h"
#include "core/px_composite.h"
#include "core/px_document.h"
#include "core/px_effect.h"
#include "core/px_fill.h"
#include "core/px_history.h"
#include "core/px_paint.h"

static uint8_t *pixel(const PxDocument *d, int layer, int x, int y) {
    return px_raster_at(d->layers[layer].pixels, x, y);
}

static void test_blend_formulas(void) {
    float b[3] = {0.5f, 0.5f, 0.5f}, s[3] = {0.5f, 0.5f, 0.5f}, o[3];
    px_blend_rgb(PX_BLEND_MULTIPLY, b, s, o);
    CHECK_NEAR(o[0], 0.25, 1e-6);
    px_blend_rgb(PX_BLEND_SCREEN, b, s, o);
    CHECK_NEAR(o[0], 0.75, 1e-6);
    px_blend_rgb(PX_BLEND_DIFFERENCE, b, s, o);
    CHECK_NEAR(o[0], 0.0, 1e-6);
    px_blend_rgb(PX_BLEND_HARD_MIX, b, s, o);
    CHECK_NEAR(o[0], 1.0, 1e-6);

    /* Sobrepor com camada 50% cinza não altera o fundo */
    float bg[3] = {0.2f, 0.6f, 0.9f}, gray[3] = {0.5f, 0.5f, 0.5f};
    px_blend_rgb(PX_BLEND_OVERLAY, bg, gray, o);
    CHECK_NEAR(o[0], 0.2, 1e-5);
    CHECK_NEAR(o[2], 0.9, 1e-5);

    /* Luminosidade de um cinza sobre um cinza devolve o cinza da camada */
    float g1[3] = {0.3f, 0.3f, 0.3f}, g2[3] = {0.7f, 0.7f, 0.7f};
    px_blend_rgb(PX_BLEND_LUMINOSITY, g1, g2, o);
    CHECK_NEAR(o[1], 0.7, 1e-5);

    /* identificadores ida e volta */
    for (int m = 0; m < PX_BLEND_COUNT; ++m) CHECK((int)px_blend_from_id(px_blend_id((PxBlendMode)m)) == m);
    CHECK(px_blend_from_id("nao-existe") == PX_BLEND_NORMAL);
}

static void test_blend_over(void) {
    float dst[4] = {0, 0, 0, 0}, src[4] = {1, 0, 0, 0.5f};
    px_blend_over(PX_BLEND_MULTIPLY, dst, src); /* sobre transparente vale a cor pura */
    CHECK_NEAR(dst[0], 1.0, 1e-6);
    CHECK_NEAR(dst[3], 0.5, 1e-6);

    float white[4] = {1, 1, 1, 1}, red[4] = {1, 0, 0, 0.5f};
    px_blend_over(PX_BLEND_NORMAL, white, red);
    CHECK_NEAR(white[0], 1.0, 1e-6);
    CHECK_NEAR(white[1], 0.5, 1e-6);
    CHECK_NEAR(white[3], 1.0, 1e-6);
}

static void test_composite(void) {
    PxDocument *d = px_doc_new(4, 4, px_rgba(255, 255, 255, 255));
    int top = px_doc_add_layer(d, NULL);
    PxRaster *r = d->layers[top].pixels;
    for (int i = 0; i < 16; ++i) memcpy(r->data + i * 4, (uint8_t[]){255, 0, 0, 255}, 4);
    d->layers[top].opacity = 0.5f;
    PxRaster *c = px_composite(d);
    const uint8_t *p = px_raster_at(c, 1, 1);
    CHECK(p[0] == 255 && p[1] == 128 && p[2] == 128 && p[3] == 255);
    px_raster_release(c);

    d->layers[top].visible = false;
    c = px_composite(d);
    CHECK(px_raster_at(c, 0, 0)[1] == 255);
    px_raster_release(c);
    px_doc_free(d);
}

static void test_layers(void) {
    PxDocument *d = px_doc_new(8, 8, px_rgba(0, 0, 0, 0));
    CHECK(d->layer_count == 1);
    int a = px_doc_add_layer(d, "A");
    int b = px_doc_add_layer(d, "B");
    CHECK(a == 1 && b == 2 && d->active == 2);
    CHECK(px_doc_move_layer(d, 2, 0));
    CHECK(strcmp(d->layers[0].name, "B") == 0 && d->active == 0);
    int dup = px_doc_duplicate_layer(d, 0);
    CHECK(dup == 1 && d->layers[1].pixels == d->layers[0].pixels); /* compartilhado */
    CHECK(px_doc_delete_layer(d, 1));
    CHECK(d->layer_count == 3);
    while (d->layer_count > 1) px_doc_delete_layer(d, 0);
    CHECK(!px_doc_delete_layer(d, 0)); /* nunca fica sem camadas */
    px_doc_free(d);
}

static void test_merge_and_flatten(void) {
    PxDocument *d = px_doc_new(2, 2, px_rgba(0, 0, 255, 255));
    int top = px_doc_add_layer(d, NULL);
    memcpy(px_raster_at(d->layers[top].pixels, 0, 0), (uint8_t[]){255, 0, 0, 255}, 4);
    CHECK(px_doc_merge_down(d, top));
    CHECK(d->layer_count == 1 && d->active == 0);
    CHECK(pixel(d, 0, 0, 0)[0] == 255 && pixel(d, 0, 1, 1)[2] == 255);

    px_doc_add_layer(d, NULL);
    d->layers[0].visible = false;
    px_doc_flatten(d); /* camada oculta some; fundo branco */
    CHECK(d->layer_count == 1 && pixel(d, 0, 0, 0)[0] == 255 && pixel(d, 0, 0, 0)[1] == 255);
    px_doc_free(d);
}

static void test_geometry(void) {
    PxDocument *d = px_doc_new(3, 2, px_rgba(0, 0, 0, 255));
    memcpy(pixel(d, 0, 0, 0), (uint8_t[]){255, 0, 0, 255}, 4);
    px_doc_rotate(d, 1);
    CHECK(d->width == 2 && d->height == 3);
    CHECK(pixel(d, 0, 1, 0)[0] == 255); /* canto superior esquerdo foi para o superior direito */
    px_doc_rotate(d, 3);
    CHECK(d->width == 3 && d->height == 2 && pixel(d, 0, 0, 0)[0] == 255);

    px_doc_flip(d, true);
    CHECK(pixel(d, 0, 2, 0)[0] == 255);

    px_doc_resize_canvas(d, 5, 4, 1, 1);
    CHECK(d->layers[0].x == 1 && d->layers[0].y == 1);

    px_doc_crop(d, px_rect(1, 1, 3, 2));
    CHECK(d->width == 3 && d->layers[0].x == 0 && pixel(d, 0, 2, 0)[0] == 255);

    px_doc_resize_image(d, 6, 4, PX_RESAMPLE_NEAREST);
    CHECK(d->width == 6 && d->height == 4 && pixel(d, 0, 5, 0)[0] == 255);
    px_doc_free(d);
}

static void test_selection(void) {
    PxDocument *d = px_doc_new(10, 10, px_rgba(255, 255, 255, 255));
    PxMask *m = px_mask_new(10, 10);
    px_mask_fill_rect(m, px_rect(2, 2, 4, 4));
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);
    PxRect b;
    CHECK(px_doc_selection_bounds(d, &b) && b.x == 2 && b.w == 4);

    PxMask *sub = px_mask_new(10, 10);
    px_mask_fill_rect(sub, px_rect(2, 2, 2, 4));
    px_doc_apply_selection(d, sub, PX_SEL_SUBTRACT);
    CHECK(px_doc_selection_bounds(d, &b) && b.x == 4 && b.w == 2);

    px_doc_invert_selection(d);
    CHECK(px_mask_get(d->selection, 0, 0) == 255 && px_mask_get(d->selection, 4, 4) == 0);
    px_doc_deselect(d);
    CHECK(d->selection == NULL);

    /* área da elipse ≈ π r² */
    PxMask *e = px_mask_new(100, 100);
    px_mask_fill_ellipse(e, px_rect(0, 0, 100, 100));
    double area = 0;
    for (int i = 0; i < 100 * 100; ++i) area += e->data[i] / 255.0;
    CHECK_NEAR(area, 3.14159265 * 50 * 50, 40.0);
    px_mask_release(e);

    /* triângulo retângulo de catetos 10: área 50 */
    PxMask *t = px_mask_new(20, 20);
    float tri[] = {0, 0, 10, 0, 0, 10};
    px_mask_fill_polygon(t, tri, 3);
    area = 0;
    for (int i = 0; i < 400; ++i) area += t->data[i] / 255.0;
    CHECK_NEAR(area, 50.0, 1.5);
    px_mask_release(t);

    /* contorno de um quadrado 3 x 3: 4 segmentos (2 horizontais e 2 verticais) */
    PxMask *sq = px_mask_new(10, 10);
    px_mask_fill_rect(sq, px_rect(2, 2, 3, 3));
    float *segs = NULL;
    int n = px_mask_outline(sq, &segs);
    CHECK(n == 4);
    float len = 0;
    for (int i = 0; i < n; ++i) len += fabsf(segs[i * 4 + 2] - segs[i * 4]) + fabsf(segs[i * 4 + 3] - segs[i * 4 + 1]);
    CHECK_NEAR(len, 12.0, 1e-6); /* perímetro */
    free(segs);
    px_mask_release(sq);
    px_doc_free(d);
}

/* Referência ingênua (varredura da máscara inteira) para as versões rápidas de px_mask.c. */
static bool reference_bounds(const PxMask *m, PxRect *out) {
    int x0 = m->width, y0 = m->height, x1 = -1, y1 = -1;
    for (int y = 0; y < m->height; ++y)
        for (int x = 0; x < m->width; ++x)
            if (m->data[(size_t)y * m->width + x]) {
                x0 = px_mini(x0, x), x1 = px_maxi(x1, x), y0 = px_mini(y0, y), y1 = px_maxi(y1, y);
            }
    if (x1 < 0) return false;
    *out = px_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    return true;
}

static int reference_outline(const PxMask *m, float **segments) {
    const int W = m->width, H = m->height;
    int count = 0, cap = 64;
    float *xy = px_malloc((size_t)cap * 4u * sizeof(float));
#define IN(x, y) ((x) >= 0 && (y) >= 0 && (x) < W && (y) < H && m->data[(size_t)(y) * W + (x)] >= 128)
#define PUSH(a, b, c, d_)                                                                                              \
    do {                                                                                                               \
        if (count == cap) xy = px_realloc(xy, (size_t)(cap *= 2) * 4u * sizeof(float));                                \
        float *s_ = xy + (size_t)count++ * 4u;                                                                         \
        s_[0] = (float)(a), s_[1] = (float)(b), s_[2] = (float)(c), s_[3] = (float)(d_);                               \
    } while (0)
    for (int y = 0; y <= H; ++y) {
        int run = -1;
        for (int x = 0; x <= W; ++x) {
            bool edge = x < W && IN(x, y - 1) != IN(x, y);
            if (edge && run < 0) run = x;
            if (!edge && run >= 0) {
                PUSH(run, y, x, y);
                run = -1;
            }
        }
    }
    int *start = px_malloc((size_t)(W + 1) * sizeof(int));
    for (int x = 0; x <= W; ++x) start[x] = -1;
    for (int y = 0; y <= H; ++y)
        for (int x = 0; x <= W; ++x) {
            bool edge = y < H && IN(x - 1, y) != IN(x, y);
            if (edge && start[x] < 0) start[x] = y;
            if (!edge && start[x] >= 0) {
                PUSH(x, start[x], x, y);
                start[x] = -1;
            }
        }
#undef PUSH
#undef IN
    free(start);
    *segments = xy;
    return count;
}

/* Limites, vazio e contorno por varredura parcial dão exatamente o mesmo que a varredura inteira. */
static void test_mask_scans_match_reference(void) {
    uint32_t seed = 7u;
    const int sizes[][2] = {{1, 1}, {7, 3}, {9, 1}, {1, 13}, {33, 17}, {64, 64}, {129, 70}};
    for (size_t k = 0; k < PX_ARRAY_LEN(sizes); ++k) {
        const int w = sizes[k][0], h = sizes[k][1];
        for (int trial = 0; trial < 60; ++trial) {
            PxMask *m = px_mask_new(w, h);
            int dots = trial % 6; /* 0 = vazia; depois pontos soltos, retângulos e valores abaixo de 128 */
            for (int i = 0; i < dots; ++i) {
                seed = seed * 1664525u + 1013904223u;
                int x = (int)(seed >> 8) % w, y = (int)(seed >> 16) % h;
                int rw = 1 + (int)(seed >> 4) % px_maxi(1, w / 3), rh = 1 + (int)(seed >> 12) % px_maxi(1, h / 3);
                uint8_t value = (seed >> 28) < 4 ? 40 : 255;
                for (int yy = y; yy < px_mini(h, y + rh); ++yy)
                    for (int xx = x; xx < px_mini(w, x + rw); ++xx) m->data[(size_t)yy * w + xx] = value;
            }
            PxRect fast = {0}, slow = {0};
            bool has_fast = px_mask_bounds(m, &fast), has_slow = reference_bounds(m, &slow);
            CHECK(has_fast == has_slow);
            CHECK(px_mask_is_empty(m) == !has_slow);
            if (has_fast && has_slow)
                CHECK(fast.x == slow.x && fast.y == slow.y && fast.w == slow.w && fast.h == slow.h);
            float *a = NULL, *b = NULL;
            int na = px_mask_outline(m, &a), nb = reference_outline(m, &b);
            CHECK(na == nb);
            if (na == nb && na) CHECK(memcmp(a, b, (size_t)na * 4u * sizeof(float)) == 0);
            free(a);
            free(b);
            px_mask_release(m);
        }
    }
}

static void test_history_cow(void) {
    PxDocument *d = px_doc_new(4, 4, px_rgba(255, 255, 255, 255));
    PxHistory h;
    px_history_init(&h, d, "Novo", 50);

    PxStroke s;
    PxBrush brush;
    px_brush_init(&brush, 3, 1.0f);
    CHECK(px_stroke_begin(&s, d, &brush, PX_PAINT_BRUSH, px_rgba(0, 0, 0, 255)));
    px_stroke_to(&s, d, 2.5f, 2.5f); /* centro do pixel (2, 2) */
    px_stroke_end(&s);
    px_history_push(&h, d, "Pincel");

    /* o estado inicial não foi afetado pela pintura (cópia na escrita) */
    CHECK(px_raster_at(h.entries[0].state->layers[0].pixels, 2, 2)[0] == 255);
    CHECK(pixel(d, 0, 2, 2)[0] == 0);

    const PxDocument *prev = px_history_undo(&h);
    CHECK(prev && px_raster_at(prev->layers[0].pixels, 2, 2)[0] == 255);
    CHECK(!px_history_can_undo(&h) && px_history_can_redo(&h));
    CHECK(px_history_redo(&h) != NULL);

    /* limite de estados */
    PxHistory small;
    px_history_init(&small, d, "0", 3);
    for (int i = 0; i < 10; ++i) px_history_push(&small, d, "x");
    CHECK(small.count == 3 && small.current == 2);
    px_history_free(&small);

    px_history_free(&h);
    px_doc_free(d);
}

static void test_brush_opacity_cap(void) {
    PxDocument *d = px_doc_new(20, 20, px_rgba(0, 0, 0, 0));
    PxBrush b;
    px_brush_init(&b, 9, 1.0f);
    b.opacity = 0.5f;
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, px_rgba(255, 0, 0, 255)));
    for (int i = 0; i < 5; ++i) px_stroke_to(&s, d, 10.5f, 10.5f); /* passa várias vezes no mesmo ponto */
    px_stroke_to(&s, d, 12.5f, 10.5f);
    px_stroke_to(&s, d, 10.5f, 10.5f);
    px_stroke_end(&s);
    CHECK_NEAR(pixel(d, 0, 10, 10)[3], 128, 1); /* nunca passa da opacidade no mesmo traço */

    /* borracha */
    b.opacity = 1.0f;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_ERASER, px_rgba(0, 0, 0, 255)));
    px_stroke_to(&s, d, 10.5f, 10.5f);
    px_stroke_end(&s);
    CHECK(pixel(d, 0, 10, 10)[3] == 0);

    d->layers[0].locked = true;
    CHECK(!px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, px_rgba(0, 0, 0, 255)));
    px_doc_free(d);
}

static void test_fill_and_wand(void) {
    PxDocument *d = px_doc_new(10, 10, px_rgba(255, 255, 255, 255));
    /* parede vertical preta na coluna 5 */
    for (int y = 0; y < 10; ++y) memcpy(pixel(d, 0, 5, y), (uint8_t[]){0, 0, 0, 255}, 4);
    PxMask *m = px_similar_region(d->layers[0].pixels, 0, 0, 10, true);
    PxRect b;
    CHECK(px_mask_bounds(m, &b) && b.x == 0 && b.w == 5 && b.h == 10);
    PxMask *all = px_similar_region(d->layers[0].pixels, 0, 0, 10, false);
    CHECK(px_mask_bounds(all, &b) && b.w == 10);
    px_mask_release(all);

    PxRect dirty;
    CHECK(px_fill_mask(d, m, px_rgba(0, 255, 0, 255), 1.0f, &dirty));
    CHECK(pixel(d, 0, 0, 0)[1] == 255 && pixel(d, 0, 0, 0)[0] == 0);
    CHECK(pixel(d, 0, 7, 0)[0] == 255); /* do outro lado da parede, intacto */
    px_mask_release(m);

    CHECK(px_draw_gradient(d, 0, 0, 10, 0, PX_GRADIENT_LINEAR, px_rgba(0, 0, 0, 255),
                           px_rgba(255, 255, 255, 255), 1.0f, &dirty));
    CHECK(pixel(d, 0, 0, 0)[0] < pixel(d, 0, 9, 0)[0]);
    px_doc_free(d);
}

static void test_effects(void) {
    PxDocument *d = px_doc_new(16, 16, px_rgba(200, 100, 50, 255));
    PxRaster *orig = px_raster_retain(d->layers[0].pixels);
    PxEffect e;

    px_effect_init(&e, PX_FX_INVERT);
    CHECK(px_effect_apply(d, 0, orig, &e));
    CHECK(pixel(d, 0, 3, 3)[0] == 55);

    /* desfoque de imagem uniforme não muda nada (inclusive nas bordas) */
    px_effect_init(&e, PX_FX_GAUSSIAN_BLUR);
    px_effect_set(&e, "radius", 5);
    CHECK(px_effect_apply(d, 0, orig, &e));
    CHECK_NEAR(pixel(d, 0, 0, 0)[0], 200, 1);
    CHECK_NEAR(pixel(d, 0, 8, 8)[1], 100, 1);

    px_effect_init(&e, PX_FX_LEVELS); /* níveis neutros = identidade */
    CHECK(px_effect_apply(d, 0, orig, &e));
    CHECK(pixel(d, 0, 1, 1)[2] == 50);

    /* com seleção, só a área selecionada muda */
    PxMask *m = px_mask_new(16, 16);
    px_mask_fill_rect(m, px_rect(0, 0, 8, 16));
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);
    px_effect_init(&e, PX_FX_DESATURATE);
    CHECK(px_effect_apply(d, 0, orig, &e));
    CHECK(pixel(d, 0, 2, 2)[0] == pixel(d, 0, 2, 2)[2]);
    CHECK(pixel(d, 0, 12, 2)[0] == 200);

    for (int k = 0; k < PX_FX_COUNT; ++k) { /* todos rodam sem estourar */
        px_effect_init(&e, (PxEffectKind)k);
        CHECK(px_effect_apply(d, 0, orig, &e));
    }
    px_raster_release(orig);
    px_doc_free(d);
}

/* Valores inválidos (NaN) e posições absurdas não podem chegar a pixels nem a int. */
static void test_numeric_guards(void) {
    CHECK(px_clampf(NAN, 2.0f, 5.0f) == 2.0f && px_clampf(9.0f, 2.0f, 5.0f) == 5.0f && px_clampf(3.0f, 2.0f, 5.0f) == 3.0f);
    CHECK(px_clamp01(NAN) == 0.0f && px_clamp01(-INFINITY) == 0.0f && px_clamp01(INFINITY) == 1.0f);
    CHECK(px_byte(NAN) == 0 && px_byte(2.0f) == 255 && px_byte(0.5f) == 128);
    CHECK(px_layer_offset_clamp(INT64_MAX, 10) == PX_LAYER_OFFSET_LIMIT - 10);
    CHECK(px_layer_offset_clamp(INT64_MIN, 10) == -PX_LAYER_OFFSET_LIMIT);
    CHECK(px_layer_offset_clamp(-7, 10) == -7);

    PxDocument *d = px_doc_new(8, 8, px_rgba(1, 2, 3, 255));
    d->layers[0].x = PX_LAYER_OFFSET_LIMIT - 8; /* já na borda da faixa */
    px_doc_resize_canvas(d, PX_MAX_DIM, 8, 2, 0);
    CHECK(d->layers[0].x == PX_LAYER_OFFSET_LIMIT - 8);
    px_doc_free(d);
}

void run_core_tests(void) {
    run_test("NaN e limites de posição", test_numeric_guards);
    run_test("mesclagem: fórmulas", test_blend_formulas);
    run_test("mesclagem: camada sobre fundo", test_blend_over);
    run_test("composição", test_composite);
    run_test("camadas", test_layers);
    run_test("mesclar abaixo e achatar", test_merge_and_flatten);
    run_test("girar, espelhar, tela, cortar, redimensionar", test_geometry);
    run_test("seleção e máscaras", test_selection);
    run_test("máscara: limites, vazio e contorno iguais à varredura inteira", test_mask_scans_match_reference);
    run_test("histórico e cópia na escrita", test_history_cow);
    run_test("pincel: limite de opacidade e borracha", test_brush_opacity_cap);
    run_test("balde, varinha e degradê", test_fill_and_wand);
    run_test("ajustes e filtros", test_effects);
}
