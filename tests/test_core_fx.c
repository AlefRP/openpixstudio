/*
 * test_core_fx.c — núcleo: registro de efeitos, curvas, efeitos novos, operações de
 * seleção, máscara de camada, transformação com máscara e histograma.
 *
 * Executável próprio (não depende do editor): `ctest -R openpixstudio_core_fx_tests`.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "core/px_curve.h"
#include "core/px_effect.h"
#include "core/px_histogram.h"
#include "core/px_layer_mask.h"
#include "core/px_transform.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

static uint8_t *pixel(const PxDocument *d, int layer, int x, int y) {
    return px_raster_at(d->layers[layer].pixels, x, y);
}

/* Imagem de teste com um degradê e cores variadas, sem transparência. */
static PxRaster *sample_image(int w, int h) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(r, x, y);
            p[0] = (uint8_t)(x * 255 / (w - 1));
            p[1] = (uint8_t)(y * 255 / (h - 1));
            p[2] = (uint8_t)((x + y) * 255 / (w + h - 2));
            p[3] = 255;
        }
    return r;
}

static bool rasters_equal(const PxRaster *a, const PxRaster *b) {
    return a->width == b->width && a->height == b->height && memcmp(a->data, b->data, px_raster_bytes(a)) == 0;
}

/* Maior diferença, em níveis de 8 bits, entre duas imagens do mesmo tamanho. */
static int max_difference(const PxRaster *a, const PxRaster *b) {
    int worst = 0;
    for (size_t i = 0; i < px_raster_bytes(a); ++i) {
        int diff = abs((int)a->data[i] - (int)b->data[i]);
        if (diff > worst) worst = diff;
    }
    return worst;
}

/* ---------------------------------------------------------------------------
 * Registro e parâmetros
 * ------------------------------------------------------------------------- */

static void test_registry_is_consistent(void) {
    for (int k = 0; k < PX_FX_COUNT; ++k) {
        const PxEffectInfo *info = px_effect_info((PxEffectKind)k);
        CHECK(info != NULL);
        if (!info) continue;
        CHECK(info->id && info->id[0] && info->name && info->name[0] && info->run != NULL);
        CHECK(info->param_count >= 0 && info->param_count <= PX_FX_MAX_PARAMS);
        CHECK((int)px_effect_from_id(info->id) == k); /* identificadores únicos */
        CHECK((info->group == PX_FXG_ADJUST) == !px_effect_is_filter((PxEffectKind)k));
        for (int i = 0; i < PX_FX_MAX_PARAMS; ++i) {
            const PxParam *p = &info->params[i];
            if (i >= info->param_count) {
                CHECK(p->id == NULL); /* nada declarado além de param_count */
                continue;
            }
            CHECK(p->id && p->id[0] && p->label && p->label[0] && p->unit != NULL);
            CHECK(p->min <= p->def && p->def <= p->max);
            CHECK(px_effect_param_index((PxEffectKind)k, p->id) == i);
            if (p->type == PX_PARAM_CHOICE) CHECK(p->choices && strchr(p->choices, '|') != NULL);
        }
    }
    CHECK(px_effect_from_id("nao-existe") == PX_FX_COUNT);
    CHECK(px_effect_from_id(NULL) == PX_FX_COUNT);
    CHECK(px_effect_info(PX_FX_COUNT) == NULL);
    CHECK(strcmp(px_effect_group_name(PX_FXG_BLUR), "Desfoque") == 0);
    CHECK(!px_effect_has_params(PX_FX_INVERT) && px_effect_has_params(PX_FX_CURVES));
}

static void test_values_are_clamped(void) {
    PxEffect e;
    px_effect_init(&e, PX_FX_GAUSSIAN_BLUR);
    CHECK_NEAR(px_effect_get(&e, "radius"), 2.0, 1e-6);
    CHECK(px_effect_set(&e, "radius", 9999.0f));
    CHECK_NEAR(px_effect_get(&e, "radius"), 250.0, 1e-6);
    CHECK(px_effect_set(&e, "radius", NAN)); /* valor inválido volta ao padrão */
    CHECK_NEAR(px_effect_get(&e, "radius"), 2.0, 1e-6);
    CHECK(!px_effect_set(&e, "nao-existe", 1.0f));

    px_effect_init(&e, PX_FX_LEVELS);
    CHECK(px_effect_set(&e, "channel", 2.4f));
    CHECK_NEAR(px_effect_get(&e, "channel"), 2.0, 1e-6); /* listas são arredondadas */

    PxEffect other = e;
    CHECK(px_effect_equal(&e, &other));
    px_effect_set(&other, "gamma", 1.5f);
    CHECK(!px_effect_equal(&e, &other));

    PxColor8 c = px_color_unpack(px_color_pack(px_rgba(236, 138, 0, 255)));
    CHECK(c.r == 236 && c.g == 138 && c.b == 0);
}

static void test_every_effect_runs(void) {
    PxRaster *src = sample_image(24, 18);
    PxRaster *copy = px_raster_clone(src);
    for (int k = 0; k < PX_FX_COUNT; ++k) {
        PxEffect e;
        px_effect_init(&e, (PxEffectKind)k);
        PxRaster *dst = px_raster_new(src->width, src->height);
        px_effect_run(&e, src, dst);
        CHECK(rasters_equal(src, copy)); /* a origem nunca é alterada */
        px_raster_release(dst);
    }
    /* imagens de um pixel não podem estourar nada */
    PxRaster *tiny = px_raster_new_filled(1, 1, px_rgba(120, 60, 200, 255));
    for (int k = 0; k < PX_FX_COUNT; ++k) {
        PxEffect e;
        px_effect_init(&e, (PxEffectKind)k);
        PxRaster *dst = px_raster_new(1, 1);
        px_effect_run(&e, tiny, dst);
        px_raster_release(dst);
    }
    px_raster_release(tiny);
    px_raster_release(copy);
    px_raster_release(src);
}

/* ---------------------------------------------------------------------------
 * Curvas
 * ------------------------------------------------------------------------- */

static void test_curve(void) {
    PxCurve c;
    px_curve_reset(&c);
    CHECK(px_curve_is_identity(&c));
    uint8_t lut[256];
    px_curve_lut(&c, lut);
    for (int v = 0; v < 256; ++v) CHECK(lut[v] == v);

    /* pontos fora de ordem, repetidos e fora da faixa */
    float messy[] = {1.0f, 1.0f, 0.5f, 0.75f, 0.0f, 0.0f, 0.5f, 0.1f, 2.0f, -1.0f};
    px_curve_set(&c, messy, 5);
    CHECK(c.count == 3 && c.x[0] == 0.0f && c.x[1] == 0.5f && c.x[2] == 1.0f);
    CHECK_NEAR(px_curve_eval(&c, 0.5f), 0.75, 1e-5); /* passa pelos pontos */
    CHECK(!px_curve_is_identity(&c));
    px_curve_lut(&c, lut);
    for (int v = 1; v < 256; ++v) CHECK(lut[v] >= lut[v - 1]); /* monótona: sem ondas */
    CHECK(lut[0] == 0 && lut[255] == 255 && lut[128] > 128);

    px_curve_set(&c, messy, 1); /* um ponto só: volta à identidade */
    CHECK(px_curve_is_identity(&c));

    /* degrau acentuado: a curva não pode passar de 0..1 */
    float step[] = {0.0f, 0.0f, 0.45f, 0.0f, 0.55f, 1.0f, 1.0f, 1.0f};
    px_curve_set(&c, step, 4);
    for (int i = 0; i <= 100; ++i) {
        float y = px_curve_eval(&c, (float)i / 100.0f);
        CHECK(y >= 0.0f && y <= 1.0f);
    }
}

/* ---------------------------------------------------------------------------
 * Efeitos: propriedades que precisam valer
 * ------------------------------------------------------------------------- */

static PxRaster *run(PxEffect *e, const PxRaster *src) {
    PxRaster *dst = px_raster_new(src->width, src->height);
    px_effect_run(e, src, dst);
    return dst;
}

static void test_neutral_settings_keep_the_image(void) {
    PxRaster *src = sample_image(20, 16);
    /* efeitos cujos valores padrão (ou neutros) não devem mudar nada */
    PxEffectKind neutral[] = {PX_FX_BRIGHTNESS_CONTRAST, PX_FX_LEVELS, PX_FX_CURVES, PX_FX_EXPOSURE,
                              PX_FX_VIBRANCE,            PX_FX_HUE_SATURATION, PX_FX_COLOR_BALANCE,
                              PX_FX_TEMPERATURE,         PX_FX_OFFSET};
    for (size_t i = 0; i < PX_ARRAY_LEN(neutral); ++i) {
        PxEffect e;
        px_effect_init(&e, neutral[i]);
        PxRaster *dst = run(&e, src);
        CHECK(max_difference(src, dst) <= 1);
        px_raster_release(dst);
    }
    PxEffect e;
    px_effect_init(&e, PX_FX_TWIRL);
    px_effect_set(&e, "angle", 0.0f);
    PxRaster *dst = run(&e, src);
    CHECK(max_difference(src, dst) <= 1);
    px_raster_release(dst);

    px_effect_init(&e, PX_FX_WAVE);
    px_effect_set(&e, "amplitude", 0.0f);
    dst = run(&e, src);
    CHECK(max_difference(src, dst) <= 1);
    px_raster_release(dst);

    px_effect_init(&e, PX_FX_VIGNETTE);
    px_effect_set(&e, "amount", 0.0f);
    dst = run(&e, src);
    CHECK(rasters_equal(src, dst));
    px_raster_release(dst);
    px_raster_release(src);
}

static void test_uniform_image_survives_neighbourhood_filters(void) {
    PxRaster *flat = px_raster_new_filled(17, 13, px_rgba(200, 100, 50, 255));
    PxEffectKind kinds[] = {PX_FX_GAUSSIAN_BLUR, PX_FX_BOX_BLUR, PX_FX_MOTION_BLUR, PX_FX_SHARPEN,
                            PX_FX_UNSHARP_MASK,  PX_FX_MEDIAN,   PX_FX_PIXELATE,    PX_FX_OIL_PAINT,
                            PX_FX_MINIMUM,       PX_FX_MAXIMUM,  PX_FX_PINCH,       PX_FX_TWIRL};
    for (size_t i = 0; i < PX_ARRAY_LEN(kinds); ++i) {
        PxEffect e;
        px_effect_init(&e, kinds[i]);
        PxRaster *dst = run(&e, flat);
        CHECK(max_difference(flat, dst) <= 1); /* inclusive nas bordas */
        px_raster_release(dst);
    }
    px_raster_release(flat);
}

static void test_tone_effects(void) {
    PxRaster *src = sample_image(32, 8);
    PxEffect e;

    px_effect_init(&e, PX_FX_INVERT);
    PxRaster *once = run(&e, src), *twice = run(&e, once);
    CHECK(rasters_equal(src, twice));
    CHECK(px_raster_at(once, 0, 0)[0] == 255);
    px_raster_release(once);
    px_raster_release(twice);

    /* níveis num canal só: os outros dois ficam intactos */
    px_effect_init(&e, PX_FX_LEVELS);
    px_effect_set(&e, "channel", 1.0f);
    px_effect_set(&e, "out_white", 100.0f);
    PxRaster *dst = run(&e, src);
    CHECK(px_raster_at(dst, 31, 0)[0] == 100);
    CHECK(px_raster_at(dst, 31, 7)[1] == px_raster_at(src, 31, 7)[1]);
    px_raster_release(dst);

    /* curva que escurece os meios-tons */
    px_effect_init(&e, PX_FX_CURVES);
    float darker[] = {0.0f, 0.0f, 0.5f, 0.25f, 1.0f, 1.0f};
    px_curve_set(&e.curve[0], darker, 3);
    dst = run(&e, src);
    CHECK(px_raster_at(dst, 16, 0)[0] < px_raster_at(src, 16, 0)[0]);
    CHECK(px_raster_at(dst, 31, 0)[0] == 255);
    px_raster_release(dst);

    /* um ponto de exposição clareia; a ordem dos tons se mantém */
    px_effect_init(&e, PX_FX_EXPOSURE);
    px_effect_set(&e, "exposure", 1.0f);
    dst = run(&e, src);
    CHECK(px_raster_at(dst, 10, 0)[0] > px_raster_at(src, 10, 0)[0]);
    CHECK(px_raster_at(dst, 10, 0)[0] <= px_raster_at(dst, 20, 0)[0]);
    px_raster_release(dst);

    px_effect_init(&e, PX_FX_THRESHOLD);
    dst = run(&e, src);
    for (int x = 0; x < 32; ++x) CHECK(px_raster_at(dst, x, 3)[0] == 0 || px_raster_at(dst, x, 3)[0] == 255);
    px_raster_release(dst);

    /* contraste automático estica uma imagem "lavada" até as pontas da escala */
    PxRaster *washed = px_raster_new(64, 4);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 64; ++x) {
            uint8_t v = (uint8_t)(80 + x); /* 80..143 */
            memcpy(px_raster_at(washed, x, y), (uint8_t[]){v, v, v, 255}, 4);
        }
    px_effect_init(&e, PX_FX_AUTO_CONTRAST);
    dst = run(&e, washed);
    CHECK(px_raster_at(dst, 0, 0)[0] == 0 && px_raster_at(dst, 63, 0)[0] == 255);
    px_raster_release(dst);
    px_effect_init(&e, PX_FX_AUTO_TONE);
    dst = run(&e, washed);
    CHECK(px_raster_at(dst, 0, 0)[1] == 0 && px_raster_at(dst, 63, 0)[2] == 255);
    px_raster_release(dst);
    px_raster_release(washed);
    px_raster_release(src);
}

static void test_color_effects(void) {
    PxRaster *src = sample_image(16, 16);
    PxEffect e;

    px_effect_init(&e, PX_FX_BLACK_WHITE);
    PxRaster *dst = run(&e, src);
    for (int i = 0; i < 16 * 16; ++i) CHECK(dst->data[i * 4] == dst->data[i * 4 + 1] && dst->data[i * 4 + 1] == dst->data[i * 4 + 2]);
    px_raster_release(dst);

    /* vibratilidade mexe mais numa cor apagada do que numa cor viva */
    PxRaster *two = px_raster_new(2, 1);
    memcpy(px_raster_at(two, 0, 0), (uint8_t[]){140, 120, 120, 255}, 4); /* apagada */
    memcpy(px_raster_at(two, 1, 0), (uint8_t[]){250, 20, 20, 255}, 4);   /* viva */
    px_effect_init(&e, PX_FX_VIBRANCE);
    px_effect_set(&e, "vibrance", 100.0f);
    dst = run(&e, two);
    int dull_gain = (dst->data[0] - dst->data[1]) - (140 - 120);
    int vivid_gain = (dst->data[4] - dst->data[5]) - (250 - 20);
    CHECK(dull_gain > 0 && dull_gain > vivid_gain);
    px_raster_release(dst);
    px_raster_release(two);

    /* mapa de degradê: preto → branco devolve o cinza da luminosidade */
    px_effect_init(&e, PX_FX_GRADIENT_MAP);
    e.fg = px_rgba(0, 0, 0, 255);
    e.bg = px_rgba(255, 255, 255, 255);
    dst = run(&e, src);
    PxEffect gray;
    px_effect_init(&gray, PX_FX_DESATURATE);
    PxRaster *expected = run(&gray, src);
    CHECK(max_difference(dst, expected) <= 1);
    px_raster_release(dst);
    px_effect_set(&e, "reverse", 1.0f);
    dst = run(&e, src);
    CHECK(px_raster_at(dst, 0, 0)[0] >= 254); /* o ponto mais escuro vira branco */
    px_raster_release(dst);
    px_raster_release(expected);

    /* colorir: todos os pixels com cor ficam com o mesmo matiz dominante */
    px_effect_init(&e, PX_FX_HUE_SATURATION);
    px_effect_set(&e, "colorize", 1.0f);
    px_effect_set(&e, "hue", 0.0f); /* vermelho */
    px_effect_set(&e, "saturation", 50.0f);
    dst = run(&e, src);
    const uint8_t *mid = px_raster_at(dst, 8, 8);
    CHECK(mid[0] > mid[1] && mid[1] == mid[2]);
    px_raster_release(dst);

    /* filtro de fotos quente: mais vermelho que azul num cinza */
    PxRaster *grey = px_raster_new_filled(4, 4, px_rgba(128, 128, 128, 255));
    px_effect_init(&e, PX_FX_PHOTO_FILTER);
    px_effect_set(&e, "density", 80.0f);
    dst = run(&e, grey);
    CHECK(dst->data[0] > dst->data[2]);
    px_raster_release(dst);
    px_effect_init(&e, PX_FX_TEMPERATURE);
    px_effect_set(&e, "temperature", -80.0f);
    dst = run(&e, grey);
    CHECK(dst->data[2] > dst->data[0]); /* frio: mais azul */
    px_raster_release(dst);
    px_raster_release(grey);
    px_raster_release(src);
}

static void test_spatial_effects(void) {
    PxEffect e;

    /* deslocamento de uma volta inteira, em ladrilho, devolve a imagem */
    PxRaster *src = sample_image(12, 10);
    px_effect_init(&e, PX_FX_OFFSET);
    px_effect_set(&e, "dx", 12.0f);
    px_effect_set(&e, "dy", -10.0f);
    PxRaster *dst = run(&e, src);
    CHECK(rasters_equal(src, dst));
    px_raster_release(dst);
    px_effect_set(&e, "dx", 3.0f);
    px_effect_set(&e, "dy", 0.0f);
    px_effect_set(&e, "edges", 1.0f); /* transparente */
    dst = run(&e, src);
    CHECK(px_raster_at(dst, 0, 0)[3] == 0);
    CHECK(memcmp(px_raster_at(dst, 3, 4), px_raster_at(src, 0, 4), 4) == 0);
    px_raster_release(dst);
    px_raster_release(src);

    /* um ponto branco isolado: a mediana remove, o máximo espalha, o mínimo apaga */
    PxRaster *dot = px_raster_new_filled(9, 9, px_rgba(0, 0, 0, 255));
    memcpy(px_raster_at(dot, 4, 4), (uint8_t[]){255, 255, 255, 255}, 4);
    px_effect_init(&e, PX_FX_MEDIAN);
    dst = run(&e, dot);
    CHECK(px_raster_at(dst, 4, 4)[0] == 0);
    px_raster_release(dst);
    px_effect_init(&e, PX_FX_MAXIMUM);
    px_effect_set(&e, "radius", 2.0f);
    dst = run(&e, dot);
    CHECK(px_raster_at(dst, 2, 2)[0] == 255 && px_raster_at(dst, 6, 6)[0] == 255 && px_raster_at(dst, 1, 4)[0] == 0);
    px_raster_release(dst);
    px_effect_init(&e, PX_FX_MINIMUM);
    dst = run(&e, dot);
    CHECK(px_raster_at(dst, 4, 4)[0] == 0);
    px_raster_release(dst);

    /* o desfoque de movimento horizontal espalha na linha, não na coluna */
    px_effect_init(&e, PX_FX_MOTION_BLUR);
    px_effect_set(&e, "distance", 4.0f);
    dst = run(&e, dot);
    CHECK(px_raster_at(dst, 3, 4)[0] > 0 && px_raster_at(dst, 4, 2)[0] == 0);
    px_raster_release(dst);

    /* passa-alta de uma imagem uniforme é cinza médio */
    px_effect_init(&e, PX_FX_HIGH_PASS);
    PxRaster *flat = px_raster_new_filled(8, 8, px_rgba(30, 200, 90, 255));
    dst = run(&e, flat);
    CHECK_NEAR(px_raster_at(dst, 4, 4)[0], 128, 1);
    CHECK_NEAR(px_raster_at(dst, 0, 0)[1], 128, 1);
    px_raster_release(dst);
    px_raster_release(flat);

    /* brilho difuso só clareia */
    PxRaster *lit = px_raster_new_filled(15, 15, px_rgba(20, 20, 20, 255));
    memcpy(px_raster_at(lit, 7, 7), (uint8_t[]){255, 255, 255, 255}, 4);
    px_effect_init(&e, PX_FX_GLOW);
    px_effect_set(&e, "radius", 3.0f);
    dst = run(&e, lit);
    CHECK(px_raster_at(dst, 6, 7)[0] > 20 && px_raster_at(dst, 0, 0)[0] >= 20);
    px_raster_release(dst);
    px_raster_release(lit);

    /* vinheta escurece os cantos e poupa o centro */
    PxRaster *white = px_raster_new_filled(41, 41, px_rgba(255, 255, 255, 255));
    px_effect_init(&e, PX_FX_VIGNETTE);
    dst = run(&e, white);
    CHECK(px_raster_at(dst, 20, 20)[0] == 255 && px_raster_at(dst, 0, 0)[0] < 160);
    px_raster_release(dst);
    px_raster_release(white);

    /* nuvens: mesma semente, mesma imagem; outra semente, outra imagem; sempre opaca */
    PxRaster *blank = px_raster_new(32, 32);
    px_effect_init(&e, PX_FX_CLOUDS);
    PxRaster *a = run(&e, blank), *b = run(&e, blank);
    CHECK(rasters_equal(a, b) && px_raster_at(a, 5, 5)[3] == 255);
    px_effect_set(&e, "seed", 7.0f);
    PxRaster *c = run(&e, blank);
    CHECK(!rasters_equal(a, c));
    px_raster_release(a);
    px_raster_release(b);
    px_raster_release(c);
    px_raster_release(blank);
    px_raster_release(dot);
}

static void test_blur_does_not_bleed_transparent_colours(void) {
    /* metade vermelha opaca, metade transparente com RGB verde "escondido" */
    PxRaster *src = px_raster_new(16, 4);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 16; ++x)
            memcpy(px_raster_at(src, x, y), x < 8 ? (uint8_t[]){255, 0, 0, 255} : (uint8_t[]){0, 255, 0, 0}, 4);
    PxEffect e;
    px_effect_init(&e, PX_FX_GAUSSIAN_BLUR);
    px_effect_set(&e, "radius", 2.0f);
    PxRaster *dst = run(&e, src);
    const uint8_t *edge = px_raster_at(dst, 8, 2);
    CHECK(edge[3] > 0 && edge[3] < 255); /* a borda ficou semitransparente... */
    CHECK(edge[0] >= 250 && edge[1] <= 5); /* ...mas continua vermelha: o verde não vazou */
    px_raster_release(dst);
    px_raster_release(src);
}

static void test_effect_apply_respects_selection_and_protection(void) {
    PxDocument *d = px_doc_new(8, 8, px_rgba(200, 100, 50, 255));
    PxRaster *original = px_raster_retain(d->layers[0].pixels);
    PxMask *m = px_mask_new(8, 8);
    px_mask_fill_rect(m, px_rect(0, 0, 4, 8));
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);
    PxEffect e;
    px_effect_init(&e, PX_FX_INVERT);
    CHECK(px_effect_apply(d, 0, original, &e));
    CHECK(pixel(d, 0, 1, 1)[0] == 55 && pixel(d, 0, 6, 1)[0] == 200);

    d->layers[0].locked = true;
    CHECK(!px_effect_apply(d, 0, original, &e));
    d->layers[0].locked = false;
    px_layer_set_source(&d->layers[0], "{\"kind\":\"text\"}");
    CHECK(!px_effect_apply(d, 0, original, &e)); /* camada gerada: pixels protegidos */
    CHECK(!px_effect_apply(d, 5, original, &e));
    px_raster_release(original);
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Máscaras: difusão, expandir, contrair, borda, linha
 * ------------------------------------------------------------------------- */

static double mask_area(const PxMask *m) {
    double area = 0.0;
    for (int i = 0; i < m->width * m->height; ++i) area += m->data[i] / 255.0;
    return area;
}

static void test_mask_grow_and_shrink(void) {
    PxMask *m = px_mask_new(40, 40);
    px_mask_fill_rect(m, px_rect(15, 15, 10, 10));
    px_mask_grow(m, 3.0f);
    CHECK(px_mask_get(m, 12, 20) == 255 && px_mask_get(m, 11, 20) == 0); /* 3 px para cada lado */
    CHECK(px_mask_get(m, 27, 20) == 255 && px_mask_get(m, 28, 20) == 0);
    CHECK(px_mask_get(m, 12, 12) < 128); /* canto arredondado: a diagonal fica de fora */
    PxRect b;
    CHECK(px_mask_bounds(m, &b) && b.x == 12 && b.w == 16);
    px_mask_release(m);

    m = px_mask_new(40, 40);
    px_mask_fill_rect(m, px_rect(10, 10, 20, 20));
    px_mask_grow(m, -4.0f);
    CHECK(px_mask_bounds(m, &b) && b.x == 14 && b.y == 14 && b.w == 12 && b.h == 12);
    px_mask_grow(m, -20.0f); /* contrair além do tamanho esvazia */
    CHECK(px_mask_is_empty(m));
    px_mask_release(m);

    /* a borda do documento não conta como limite ao contrair */
    m = px_mask_new_full(20, 20);
    px_mask_grow(m, -5.0f);
    CHECK(px_mask_get(m, 0, 0) == 255 && px_mask_get(m, 19, 19) == 255);
    px_mask_release(m);

    /* imagens grandes: a distância continua exata (conta em double) */
    m = px_mask_new(6000, 3);
    px_mask_fill_rect(m, px_rect(5000, 0, 10, 3));
    px_mask_grow(m, 7.0f);
    CHECK(px_mask_get(m, 4993, 1) == 255 && px_mask_get(m, 4992, 1) == 0);
    CHECK(px_mask_get(m, 5016, 1) == 255 && px_mask_get(m, 5017, 1) == 0);
    px_mask_release(m);
}

static void test_mask_feather_border_line(void) {
    PxMask *m = px_mask_new(60, 60);
    px_mask_fill_rect(m, px_rect(20, 20, 20, 20));
    double before = mask_area(m);
    px_mask_feather(m, 3.0f);
    CHECK(px_mask_get(m, 30, 30) == 255);                                /* o miolo continua cheio */
    CHECK(px_mask_get(m, 19, 30) > 0 && px_mask_get(m, 19, 30) < 255);   /* a borda virou rampa */
    CHECK_NEAR(mask_area(m), before, before * 0.02);                     /* desfocar conserva a área */
    px_mask_release(m);

    m = px_mask_new(60, 60);
    px_mask_fill_rect(m, px_rect(20, 20, 20, 20));
    PxMask *ring = px_mask_border(m, 4.0f);
    CHECK(px_mask_get(ring, 30, 30) == 0);  /* miolo vazio */
    CHECK(px_mask_get(ring, 20, 30) == 255 && px_mask_get(ring, 19, 30) == 255); /* sobre a borda */
    CHECK(px_mask_get(ring, 10, 30) == 0);
    px_mask_release(ring);
    px_mask_release(m);

    m = px_mask_new(40, 40);
    px_mask_fill_line(m, 5.0f, 20.0f, 35.0f, 20.0f, 6.0f);
    CHECK_NEAR(mask_area(m), 30.0 * 6.0, 2.0);
    CHECK(px_mask_get(m, 20, 20) == 255 && px_mask_get(m, 20, 25) == 0);
    px_mask_fill_line(m, 5.0f, 5.0f, 5.0f, 5.0f, 6.0f); /* comprimento zero: nada a fazer */
    px_mask_release(m);

    /* recorte com valor de fora e reamostragem */
    m = px_mask_new_full(4, 4);
    PxMask *grown = px_mask_crop_fill(m, px_rect(-2, -2, 8, 8), 0);
    CHECK(px_mask_get(grown, 0, 0) == 0 && px_mask_get(grown, 3, 3) == 255 && grown->width == 8);
    PxMask *revealed = px_mask_crop_fill(m, px_rect(-2, -2, 8, 8), 255);
    CHECK(px_mask_get(revealed, 0, 0) == 255);
    PxMask *big = px_mask_resampled(grown, 16, 16);
    CHECK(big->width == 16 && px_mask_get(big, 8, 8) == 255 && px_mask_get(big, 0, 0) == 0);
    px_mask_release(big);
    px_mask_release(revealed);
    px_mask_release(grown);
    px_mask_release(m);
}

static void test_selection_operations_on_document(void) {
    PxDocument *d = px_doc_new(30, 30, px_rgba(255, 255, 255, 255));
    CHECK(!px_doc_feather_selection(d, 2.0f) && !px_doc_grow_selection(d, 2.0f) && !px_doc_border_selection(d, 2.0f));
    PxMask *m = px_mask_new(30, 30);
    px_mask_fill_rect(m, px_rect(10, 10, 10, 10));
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);

    /* o estado anterior (histórico) não pode mudar: cópia na escrita */
    PxDocument *snapshot = px_doc_snapshot(d);
    CHECK(px_doc_grow_selection(d, 2.0f));
    PxRect b;
    CHECK(px_doc_selection_bounds(d, &b) && b.x == 8 && b.w == 14);
    CHECK(px_doc_selection_bounds(snapshot, &b) && b.x == 10 && b.w == 10);
    CHECK(px_doc_feather_selection(d, 1.5f));
    CHECK(px_doc_border_selection(d, 2.0f));
    CHECK(px_mask_get(d->selection, 15, 15) == 0);
    CHECK(px_doc_grow_selection(d, -30.0f) && d->selection == NULL); /* seleção vazia some */
    px_doc_free(snapshot);
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Máscara de camada
 * ------------------------------------------------------------------------- */

static void test_layer_mask_composite(void) {
    PxDocument *d = px_doc_new(8, 8, px_rgba(255, 255, 255, 255));
    int top = px_doc_add_layer(d, "Vermelha");
    for (int i = 0; i < 64; ++i) memcpy(d->layers[top].pixels->data + i * 4, (uint8_t[]){255, 0, 0, 255}, 4);

    CHECK(px_layer_mask_add(d, top, PX_MASK_HIDE_ALL));
    CHECK(!px_layer_mask_add(d, top, PX_MASK_REVEAL_ALL)); /* já tem */
    PxRaster *c = px_composite(d);
    CHECK(px_raster_at(c, 3, 3)[1] == 255); /* escondida: aparece o branco de baixo */
    px_raster_release(c);

    d->layers[top].mask_enabled = false;
    c = px_composite(d);
    CHECK(px_raster_at(c, 3, 3)[1] == 0); /* máscara desativada: a camada volta */
    px_raster_release(c);
    d->layers[top].mask_enabled = true;

    CHECK(px_layer_mask_invert(d, top));
    CHECK(d->layers[top].mask_default == 255);
    c = px_composite(d);
    CHECK(px_raster_at(c, 3, 3)[1] == 0);
    px_raster_release(c);

    /* meia máscara: mistura meio a meio */
    PxRect dirty;
    CHECK(px_layer_mask_fill(d, top, 128, &dirty) && dirty.w == 8);
    c = px_composite(d);
    CHECK_NEAR(px_raster_at(c, 3, 3)[1], 127, 2);
    px_raster_release(c);

    /* os pixels da camada não foram tocados */
    CHECK(pixel(d, top, 3, 3)[0] == 255 && pixel(d, top, 3, 3)[3] == 255);

    /* aplicar grava no alfa e remove a máscara, sem mudar a aparência */
    PxRaster *before = px_composite(d);
    CHECK(px_layer_mask_apply(d, top));
    CHECK(d->layers[top].mask == NULL && pixel(d, top, 3, 3)[3] == 128);
    PxRaster *after = px_composite(d);
    CHECK(max_difference(before, after) <= 1);
    px_raster_release(before);
    px_raster_release(after);
    CHECK(!px_layer_mask_apply(d, top) && !px_layer_mask_remove(d, top) && !px_layer_mask_invert(d, top));
    CHECK(!px_layer_mask_add(d, 9, PX_MASK_REVEAL_ALL));
    px_doc_free(d);
}

static void test_layer_mask_from_selection_and_history(void) {
    PxDocument *d = px_doc_new_empty(10, 10);
    /* camada pequena, deslocada: a máscara precisa cobrir o documento */
    px_doc_push_layer(d, px_raster_new_filled(4, 4, px_rgba(0, 0, 255, 255)), 3, 3, "Azul");
    PxMask *sel = px_mask_new(10, 10);
    px_mask_fill_rect(sel, px_rect(0, 0, 5, 10));
    px_doc_apply_selection(d, sel, PX_SEL_REPLACE);
    CHECK(px_layer_mask_add(d, 0, PX_MASK_FROM_SELECTION));
    PxLayer *l = &d->layers[0];
    CHECK(l->x == 0 && l->y == 0 && l->pixels->width == 10 && l->mask->width == 10 && l->mask->height == 10);
    CHECK(l->mask_default == 0);
    PxRaster *c = px_composite(d);
    CHECK(px_raster_at(c, 4, 4)[3] == 255 && px_raster_at(c, 5, 4)[3] == 0); /* só a metade selecionada */
    px_raster_release(c);

    /* a máscara vira seleção de volta */
    PxMask *back = px_layer_mask_as_selection(d, 0);
    CHECK(back && px_mask_get(back, 4, 4) == 255 && px_mask_get(back, 5, 4) == 0);
    px_mask_release(back);

    /* um estado do histórico compartilha a máscara; editar depois não o altera */
    PxDocument *snapshot = px_doc_snapshot(d);
    CHECK(snapshot->layers[0].mask == d->layers[0].mask);
    CHECK(px_layer_mask_fill(d, 0, 255, NULL)); /* com seleção: só a metade esquerda */
    CHECK(snapshot->layers[0].mask != d->layers[0].mask);
    CHECK(px_mask_get(snapshot->layers[0].mask, 2, 2) == 255 && px_mask_get(d->layers[0].mask, 7, 2) == 0);
    px_doc_free(snapshot);

    /* duplicar leva a máscara; apagar a cópia não derruba a original */
    int copy = px_doc_duplicate_layer(d, 0);
    CHECK(d->layers[copy].mask == d->layers[0].mask);
    CHECK(px_doc_delete_layer(d, copy) && d->layers[0].mask->refcount == 1);

    d->layers[0].locked = true;
    CHECK(!px_layer_mask_remove(d, 0) && !px_layer_mask_fill(d, 0, 0, NULL));
    d->layers[0].locked = false;
    CHECK(px_layer_mask_remove(d, 0) && d->layers[0].mask == NULL && d->layers[0].mask_default == 255);
    px_doc_free(d);
}

static void test_layer_mask_follows_geometry(void) {
    PxDocument *d = px_doc_new(6, 4, px_rgba(10, 20, 30, 255));
    CHECK(px_layer_mask_add(d, 0, PX_MASK_REVEAL_ALL));
    PxLayer *l = &d->layers[0];
    px_mask_make_unique(&l->mask);
    l->mask->data[0] = 0; /* canto superior esquerdo escondido */

    px_doc_rotate(d, 1); /* 90° horário: o canto vai para a direita em cima */
    l = &d->layers[0];
    CHECK(d->width == 4 && l->mask->width == 4 && l->mask->height == 6);
    CHECK(px_mask_get(l->mask, 3, 0) == 0 && px_mask_get(l->mask, 0, 0) == 255);

    px_doc_flip(d, true);
    CHECK(px_mask_get(d->layers[0].mask, 0, 0) == 0);

    px_doc_resize_image(d, 8, 12, PX_RESAMPLE_BILINEAR);
    l = &d->layers[0];
    CHECK(l->mask->width == 8 && l->mask->height == 12 && px_mask_get(l->mask, 0, 0) == 0);

    px_doc_crop(d, px_rect(-2, -2, 6, 6)); /* a área nova mostra a camada (máscara "revelar tudo") */
    l = &d->layers[0];
    CHECK(l->mask->width == 6 && px_mask_get(l->mask, 0, 0) == 255 && px_mask_get(l->mask, 2, 2) == 0);

    /* mesclar abaixo respeita a máscara da de cima e o resultado fica sem máscara */
    px_doc_free(d);
    d = px_doc_new(4, 4, px_rgba(0, 0, 255, 255));
    int top = px_doc_add_layer(d, NULL);
    for (int i = 0; i < 16; ++i) memcpy(d->layers[top].pixels->data + i * 4, (uint8_t[]){255, 0, 0, 255}, 4);
    CHECK(px_layer_mask_add(d, top, PX_MASK_REVEAL_ALL));
    px_mask_make_unique(&d->layers[top].mask);
    d->layers[top].mask->data[0] = 0;
    CHECK(px_doc_merge_down(d, top));
    CHECK(d->layer_count == 1 && d->layers[0].mask == NULL);
    CHECK(pixel(d, 0, 0, 0)[2] == 255 && pixel(d, 0, 1, 1)[0] == 255);
    px_doc_free(d);
}

static void test_merge_visible_and_generated_layers(void) {
    PxDocument *d = px_doc_new(4, 4, px_rgba(255, 255, 255, 255));
    CHECK(!px_doc_merge_visible(d)); /* uma camada só */
    int hidden = px_doc_add_layer(d, "Oculta");
    memcpy(pixel(d, hidden, 0, 0), (uint8_t[]){0, 255, 0, 255}, 4);
    d->layers[hidden].visible = false;
    int top = px_doc_add_layer(d, "Topo");
    memcpy(pixel(d, top, 1, 1), (uint8_t[]){255, 0, 0, 255}, 4);
    px_layer_set_source(&d->layers[top], "{\"kind\":\"text\",\"text\":\"Olá\"}");

    PxRaster *before = px_composite(d);
    CHECK(px_doc_merge_visible(d));
    CHECK(d->layer_count == 2 && d->active == 0);
    CHECK(strcmp(d->layers[1].name, "Oculta") == 0 && !d->layers[1].visible); /* a oculta fica */
    CHECK(d->layers[0].source == NULL);
    PxRaster *after = px_composite(d);
    CHECK(rasters_equal(before, after));
    px_raster_release(before);
    px_raster_release(after);
    px_doc_free(d);

    /* camada gerada: pintura é recusada, o histórico compartilha os dados, limpar libera */
    d = px_doc_new(4, 4, px_rgba(0, 0, 0, 0));
    PxLayer *l = &d->layers[0];
    px_layer_set_source(l, "{\"kind\":\"text\"}");
    CHECK(!px_layer_accepts_pixels(l) && !px_doc_prepare_layer_edit(d, 0));
    PxDocument *snapshot = px_doc_snapshot(d);
    CHECK(snapshot->layers[0].source == l->source && l->source->refcount == 2);
    px_layer_set_source(l, NULL);
    CHECK(l->source == NULL && px_layer_accepts_pixels(l) && px_doc_prepare_layer_edit(d, 0));
    CHECK(strcmp(snapshot->layers[0].source->text, "{\"kind\":\"text\"}") == 0);
    px_doc_free(snapshot);

    /* girar o documento transforma os pixels gerados: a camada vira comum */
    px_layer_set_source(&d->layers[0], "{}");
    px_doc_rotate(d, 1);
    CHECK(d->layers[0].source == NULL);
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Transformação
 * ------------------------------------------------------------------------- */

static void test_transform(void) {
    PxRaster *src = sample_image(6, 4), *out = NULL;
    PxTransform identity = {1.0, 1.0, 0.0};
    CHECK(px_raster_transform(src, &identity, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK && out == src);
    px_raster_release(out);

    PxTransform quarter = {1.0, 1.0, 90.0};
    CHECK(px_raster_transform(src, &quarter, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    PxRaster *expected = px_raster_rotated(src, 1);
    CHECK(rasters_equal(out, expected)); /* giro de 90° é exato, sem interpolar */
    px_raster_release(out);
    px_raster_release(expected);

    /* dobrar de tamanho: mesma geometria nas duas qualidades */
    PxTransform twice = {2.0, 2.0, 0.0};
    PxRaster *fast = NULL;
    CHECK(px_raster_transform(src, &twice, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    CHECK(px_raster_transform(src, &twice, PX_TRANSFORM_FAST, &fast) == PX_TRANSFORM_OK);
    CHECK(out->width == 12 && out->height == 8 && fast->width == 12 && fast->height == 8);
    CHECK(memcmp(px_raster_at(fast, 0, 0), px_raster_at(src, 0, 0), 4) == 0); /* vizinho mais próximo copia */
    CHECK(memcmp(px_raster_at(fast, 11, 7), px_raster_at(src, 5, 3), 4) == 0);
    px_raster_release(out);
    px_raster_release(fast);

    PxTransform invalid = {0.0, 1.0, 0.0};
    CHECK(px_raster_transform(src, &invalid, PX_TRANSFORM_FAST, &out) == PX_TRANSFORM_INVALID && out == NULL);
    PxTransform tiny = {1e-300, 1e-300, 33.0}; /* não pode estourar nem travar */
    CHECK(px_raster_transform(src, &tiny, PX_TRANSFORM_SMOOTH, &out) == PX_TRANSFORM_OK);
    px_raster_release(out);

    /* a máscara acompanha: mesmo tamanho do raster transformado, com o valor de fora pedido */
    PxMask *m = px_mask_new_full(6, 4), *mo = NULL;
    PxTransform tilted = {1.0, 1.0, 45.0};
    PxRect bounds;
    CHECK(px_transform_bounds(6, 4, &tilted, &bounds) == PX_TRANSFORM_OK);
    CHECK(px_mask_transform(m, &tilted, 0, &mo) == PX_TRANSFORM_OK);
    CHECK(mo->width == bounds.w && mo->height == bounds.h);
    CHECK(px_mask_get(mo, 0, 0) < 128 && px_mask_get(mo, bounds.w / 2, bounds.h / 2) == 255);
    px_mask_release(mo);
    CHECK(px_mask_transform(m, &tilted, 255, &mo) == PX_TRANSFORM_OK);
    CHECK(px_mask_get(mo, 0, 0) == 255); /* "revelar tudo": o canto novo também mostra */
    px_mask_release(mo);
    CHECK(px_mask_transform(m, &quarter, 0, &mo) == PX_TRANSFORM_OK && mo->width == 4 && mo->height == 6);
    px_mask_release(mo);
    CHECK(px_mask_transform(m, &identity, 0, &mo) == PX_TRANSFORM_OK && mo == m);
    px_mask_release(mo);
    CHECK(px_mask_transform(m, &tiny, 77, &mo) == PX_TRANSFORM_OK);
    px_mask_release(mo);
    px_mask_release(m);
    px_raster_release(src);
}

/* ---------------------------------------------------------------------------
 * Histograma
 * ------------------------------------------------------------------------- */

static void test_histogram(void) {
    PxRaster *r = px_raster_new(4, 2);
    for (int i = 0; i < 4; ++i) memcpy(px_raster_at(r, i, 0), (uint8_t[]){255, 0, 0, 255}, 4);
    memcpy(px_raster_at(r, 0, 1), (uint8_t[]){10, 20, 30, 128}, 4);
    /* os outros três da segunda linha ficam transparentes e não contam */
    PxHistogram h;
    px_histogram_compute(r, &h);
    CHECK(h.total == 5 && h.peak == 4);
    CHECK(h.bins[1][255] == 4 && h.bins[1][10] == 1 && h.bins[2][0] == 4 && h.bins[3][30] == 1);
    CHECK(h.bins[0][76] == 4); /* luma do vermelho puro: 0,299 × 255 */
    px_raster_release(r);

    /* imagem grande: amostra, mas mantém as proporções */
    r = px_raster_new_filled(2000, 2000, px_rgba(50, 50, 50, 255));
    px_histogram_compute(r, &h);
    CHECK(h.total > 0 && h.total <= 1000000 && h.bins[0][50] == h.total && h.peak == h.total);
    px_raster_release(r);
}

int main(void) {
    run_test("efeitos: registro consistente", test_registry_is_consistent);
    run_test("efeitos: valores, limites e comparação", test_values_are_clamped);
    run_test("efeitos: todos rodam sem alterar a origem", test_every_effect_runs);
    run_test("curvas: pontos, monotonia e tabela", test_curve);
    run_test("efeitos: valores neutros não mudam a imagem", test_neutral_settings_keep_the_image);
    run_test("efeitos: imagem uniforme sobrevive aos filtros de vizinhança", test_uniform_image_survives_neighbourhood_filters);
    run_test("efeitos: tom", test_tone_effects);
    run_test("efeitos: cor", test_color_effects);
    run_test("efeitos: espaciais", test_spatial_effects);
    run_test("efeitos: desfoque não vaza cor de pixel transparente", test_blur_does_not_bleed_transparent_colours);
    run_test("efeitos: seleção, bloqueio e camada gerada", test_effect_apply_respects_selection_and_protection);
    run_test("máscara: expandir e contrair", test_mask_grow_and_shrink);
    run_test("máscara: difusão, borda, linha, recorte", test_mask_feather_border_line);
    run_test("seleção: operações no documento", test_selection_operations_on_document);
    run_test("máscara de camada: composição, inverter, aplicar", test_layer_mask_composite);
    run_test("máscara de camada: da seleção, histórico, duplicar", test_layer_mask_from_selection_and_history);
    run_test("máscara de camada: acompanha girar, espelhar, cortar, mesclar", test_layer_mask_follows_geometry);
    run_test("camadas: mesclar visíveis e camadas geradas", test_merge_visible_and_generated_layers);
    run_test("transformação: qualidade, limites e máscara", test_transform);
    run_test("histograma", test_histogram);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
