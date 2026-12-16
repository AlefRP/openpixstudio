/*
 * test_fx_leva4.c — ajustes e filtros da leva 4 (especificacao/22): alcance
 * declarado, valores neutros, comportamento de cada família, efeito que lê a
 * seleção e o projeto .opx versão 6.
 *
 * `ctest -R openpixstudio_fx_leva4_tests`.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_document.h"
#include "core/px_effect.h"
#include "io/px_opx.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

/* Textura determinística com detalhe fino, degradês e alguns pixels translúcidos. */
static PxRaster *texture(int w, int h, bool with_alpha) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(r, x, y);
            uint32_t n = px_hash3((uint32_t)x, (uint32_t)y, 1234u);
            p[0] = (uint8_t)((x * 255 / (w - 1) + (int)(n & 31u)) & 255);
            p[1] = (uint8_t)(((y * 255) / (h - 1) + (int)((n >> 8) & 63u)) & 255);
            p[2] = (uint8_t)(((x / 4 + y / 4) & 1) ? 220 : 30);
            p[3] = with_alpha && ((x + 2 * y) % 7 == 0) ? (uint8_t)(n >> 24) : 255;
        }
    return r;
}

static PxRaster *run(const PxEffect *e, const PxRaster *src) {
    PxRaster *dst = px_raster_new(src->width, src->height);
    px_effect_run(e, src, dst);
    return dst;
}

static int max_difference(const PxRaster *a, const PxRaster *b) {
    int worst = 0;
    for (size_t i = 0; i < px_raster_bytes(a); ++i) {
        int diff = abs((int)a->data[i] - (int)b->data[i]);
        if (diff > worst) worst = diff;
    }
    return worst;
}

static PxRaster *crop(const PxRaster *src, PxRect r) {
    PxRaster *out = px_raster_new(r.w, r.h);
    for (int y = 0; y < r.h; ++y) memcpy(px_raster_at(out, 0, y), px_raster_at(src, r.x, r.y + y), (size_t)r.w * 4u);
    return out;
}

/* ---------------------------------------------------------------------------
 * Alcance: um recorte com folga n dá o mesmo miolo que a imagem inteira
 * ------------------------------------------------------------------------- */

static void test_declared_reach_is_enough(void) {
    PxRaster *src = texture(96, 80, true);
    const PxRect core = px_rect(37, 29, 21, 17);
    for (int k = 0; k < PX_FX_COUNT; ++k) {
        PxEffect e;
        px_effect_init(&e, (PxEffectKind)k);
        /* raios pequenos para o recorte não virar a imagem inteira */
        static const char *radii[] = {"radius", "shadow_radius", "highlight_radius"};
        for (size_t i = 0; i < PX_ARRAY_LEN(radii); ++i)
            if (px_effect_param_index(e.kind, radii[i]) >= 0 && px_effect_get(&e, radii[i]) > 3.0f)
                px_effect_set(&e, radii[i], 3.0f);
        int reach = px_effect_reach(&e);
        if (reach < 0) continue;
        PxRect area = px_rect_intersect(px_rect(core.x - reach, core.y - reach, core.w + 2 * reach, core.h + 2 * reach),
                                        px_rect(0, 0, src->width, src->height));
        PxRaster *full = run(&e, src), *part = crop(src, area), *partial = run(&e, part);
        int worst = 0;
        for (int y = core.y; y < core.y + core.h; ++y)
            for (int x = core.x; x < core.x + core.w; ++x) {
                const uint8_t *a = px_raster_at(full, x, y), *b = px_raster_at(partial, x - area.x, y - area.y);
                for (int c = 0; c < 4; ++c) worst = px_maxi(worst, abs((int)a[c] - (int)b[c]));
            }
        /* ajustes pontuais: exatos; filtros: o mesmo resultado, salvo arredondamento */
        int allowed = px_effect_is_filter(e.kind) ? 1 : 0;
        if (worst > allowed) printf("  alcance insuficiente: %s (alcance %d, diferença %d)\n", px_effect_info(e.kind)->id, reach, worst);
        CHECK(worst <= allowed);
        px_raster_release(partial);
        px_raster_release(part);
        px_raster_release(full);
    }
    px_raster_release(src);
}

/* ---------------------------------------------------------------------------
 * Valores neutros
 * ------------------------------------------------------------------------- */

static int neutral_difference(PxEffectKind kind, const char *id, float value, const PxRaster *src) {
    PxEffect e;
    px_effect_init(&e, kind);
    if (id) px_effect_set(&e, id, value);
    PxRaster *dst = run(&e, src);
    int diff = max_difference(src, dst);
    px_raster_release(dst);
    return diff;
}

static void test_neutral_values(void) {
    PxRaster *src = texture(40, 32, false);
    CHECK(neutral_difference(PX_FX_CHANNEL_MIXER, NULL, 0, src) <= 1);
    CHECK(neutral_difference(PX_FX_SELECTIVE_COLOR, NULL, 0, src) == 0);
    CHECK(neutral_difference(PX_FX_REPLACE_COLOR, NULL, 0, src) <= 1);
    CHECK(neutral_difference(PX_FX_CUSTOM, NULL, 0, src) == 0);
    CHECK(neutral_difference(PX_FX_SPHERIZE, "amount", 0, src) == 0);
    CHECK(neutral_difference(PX_FX_SHEAR, "curve", 0, src) == 0);
    CHECK(neutral_difference(PX_FX_ZIGZAG, "amount", 0, src) == 0);
    CHECK(neutral_difference(PX_FX_RIPPLE, "amount", 0, src) == 0);

    PxEffect e;
    px_effect_init(&e, PX_FX_SHADOWS_HIGHLIGHTS);
    px_effect_set(&e, "shadow_amount", 0);
    px_effect_set(&e, "highlight_amount", 0);
    PxRaster *dst = run(&e, src);
    CHECK(max_difference(src, dst) == 0);
    px_raster_release(dst);

    /* iluminação: ambiente 100 % e luz apagada devolvem a imagem */
    px_effect_init(&e, PX_FX_LIGHTING);
    px_effect_set(&e, "ambient", 100);
    px_effect_set(&e, "intensity", 0);
    dst = run(&e, src);
    CHECK(max_difference(src, dst) <= 1);
    px_raster_release(dst);

    /* nuvens por diferença com frente e fundo pretos: |v − 0| = v */
    px_effect_init(&e, PX_FX_DIFFERENCE_CLOUDS);
    e.fg = e.bg = px_rgba(0, 0, 0, 255);
    dst = run(&e, src);
    CHECK(max_difference(src, dst) <= 1);
    px_raster_release(dst);

    /* HSB e HSL: ida e volta */
    for (int mode = 0; mode < 2; ++mode) {
        PxEffect there, back;
        px_effect_init(&there, PX_FX_HSB_HSL);
        px_effect_init(&back, PX_FX_HSB_HSL);
        px_effect_set(&there, "mode", (float)mode);
        px_effect_set(&back, "mode", (float)(mode + 2));
        PxRaster *mid = run(&there, src), *again = run(&back, mid);
        CHECK(max_difference(src, again) <= 4);
        px_raster_release(again);
        px_raster_release(mid);
    }

    /* cinza não tem crominância: NTSC não muda */
    PxRaster *gray = px_raster_new(16, 4);
    for (int x = 0; x < 16; ++x)
        for (int y = 0; y < 4; ++y) {
            uint8_t v = (uint8_t)(x * 17);
            memcpy(px_raster_at(gray, x, y), (uint8_t[4]){v, v, v, 255}, 4);
        }
    CHECK(neutral_difference(PX_FX_NTSC_COLORS, NULL, 0, gray) == 0);
    px_raster_release(gray);
    px_raster_release(src);
}

static void test_uniform_image_survives(void) {
    PxRaster *flat = px_raster_new_filled(23, 19, px_rgba(180, 90, 40, 255));
    PxEffectKind kinds[] = {PX_FX_AVERAGE,      PX_FX_RADIAL_BLUR,   PX_FX_SURFACE_BLUR, PX_FX_SMART_BLUR,
                            PX_FX_LENS_BLUR,    PX_FX_TILT_SHIFT,    PX_FX_IRIS_BLUR,    PX_FX_SMART_SHARPEN,
                            PX_FX_REDUCE_NOISE, PX_FX_DUST_SCRATCHES, PX_FX_DESPECKLE,   PX_FX_CRYSTALLIZE,
                            PX_FX_FACET,        PX_FX_FRAGMENT,      PX_FX_POLAR_COORDINATES, PX_FX_RIPPLE,
                            PX_FX_SHEAR,        PX_FX_SPHERIZE,      PX_FX_ZIGZAG,       PX_FX_DIFFUSE,
                            PX_FX_WIND,         PX_FX_CUSTOM,        PX_FX_DEINTERLACE,  PX_FX_HDR_TONING};
    for (size_t i = 0; i < PX_ARRAY_LEN(kinds); ++i) {
        PxEffect e;
        px_effect_init(&e, kinds[i]);
        if (kinds[i] == PX_FX_HDR_TONING) { /* tom local neutro: só a base, sem cor */
            px_effect_set(&e, "strength", 0.1f);
            px_effect_set(&e, "saturation", 0);
        }
        PxRaster *dst = run(&e, flat);
        int diff = max_difference(flat, dst);
        if (kinds[i] == PX_FX_HDR_TONING) diff = 0; /* a compressão muda o nível; só não pode criar textura */
        if (diff > 1) printf("  imagem uniforme mudou: %s (%d)\n", px_effect_info(kinds[i])->id, diff);
        CHECK(diff <= 1);
        if (kinds[i] == PX_FX_HDR_TONING) {
            const uint8_t *first = dst->data;
            bool same = true;
            for (size_t p = 0; p < px_raster_bytes(dst); p += 4) same = same && memcmp(first, dst->data + p, 4) == 0;
            CHECK(same);
        }
        px_raster_release(dst);
    }
    px_raster_release(flat);
}

/* ---------------------------------------------------------------------------
 * Comportamento
 * ------------------------------------------------------------------------- */

static void test_adjustments(void) {
    PxRaster *px = px_raster_new(3, 1); /* vermelho, verde, cinza escuro */
    memcpy(px_raster_at(px, 0, 0), (uint8_t[4]){230, 20, 20, 255}, 4);
    memcpy(px_raster_at(px, 1, 0), (uint8_t[4]){20, 230, 20, 255}, 4);
    memcpy(px_raster_at(px, 2, 0), (uint8_t[4]){40, 40, 40, 255}, 4);

    /* misturador: o vermelho de saída passa a ser o verde de entrada */
    PxEffect e;
    px_effect_init(&e, PX_FX_CHANNEL_MIXER);
    px_effect_set(&e, "red_red", 0);
    px_effect_set(&e, "red_green", 100);
    PxRaster *dst = run(&e, px);
    CHECK(px_raster_at(dst, 0, 0)[0] == 20 && px_raster_at(dst, 1, 0)[0] == 230);
    CHECK(px_raster_at(dst, 1, 0)[1] == 230); /* as outras saídas continuam */
    px_raster_release(dst);
    px_effect_set(&e, "monochrome", 1);
    dst = run(&e, px); /* monocromático: a linha Cinza nos três canais */
    const uint8_t *m = px_raster_at(dst, 0, 0);
    CHECK(m[0] == m[1] && m[1] == m[2]);
    px_raster_release(dst);

    /* cor seletiva: ciano nos vermelhos tira vermelho só do pixel vermelho */
    px_effect_init(&e, PX_FX_SELECTIVE_COLOR);
    px_effect_set(&e, "reds_cyan", 100);
    dst = run(&e, px); /* relativo: proporcional ao ciano que já existe (pouco num vermelho forte) */
    CHECK(px_raster_at(dst, 0, 0)[0] < 220);
    CHECK(memcmp(px_raster_at(dst, 1, 0), px_raster_at(px, 1, 0), 4) == 0);
    px_raster_release(dst);
    px_effect_set(&e, "method", 1);
    dst = run(&e, px); /* absoluto: soma o ajuste ponderado */
    CHECK(px_raster_at(dst, 0, 0)[0] < 60);
    CHECK(memcmp(px_raster_at(dst, 1, 0), px_raster_at(px, 1, 0), 4) == 0);
    px_raster_release(dst);

    /* substituir cor: o vermelho gira 120° e vira verde; o verde fica */
    px_effect_init(&e, PX_FX_REPLACE_COLOR);
    px_effect_set(&e, "color", (float)0xE61414);
    px_effect_set(&e, "hue", 120);
    dst = run(&e, px);
    CHECK(px_raster_at(dst, 0, 0)[1] > 150 && px_raster_at(dst, 0, 0)[0] < 100);
    CHECK(abs(px_raster_at(dst, 1, 0)[1] - 230) <= 1 && abs(px_raster_at(dst, 1, 0)[0] - 20) <= 1);
    px_raster_release(dst);

    /* sombras/realces: clareia o escuro */
    px_effect_init(&e, PX_FX_SHADOWS_HIGHLIGHTS);
    px_effect_set(&e, "shadow_amount", 100);
    dst = run(&e, px);
    CHECK(px_raster_at(dst, 2, 0)[0] > 50);
    px_raster_release(dst);
    px_raster_release(px);

    /* cor automática: uma dominante amarela vira cinza */
    PxRaster *cast = px_raster_new(32, 8);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 32; ++x) {
            uint8_t v = (uint8_t)(40 + x * 5);
            memcpy(px_raster_at(cast, x, y), (uint8_t[4]){(uint8_t)px_mini(255, v + 30), (uint8_t)px_mini(255, v + 25), v, 255}, 4);
        }
    px_effect_init(&e, PX_FX_AUTO_COLOR);
    dst = run(&e, cast);
    const uint8_t *mid = px_raster_at(dst, 16, 4), *before = px_raster_at(cast, 16, 4);
    CHECK(abs(mid[0] - mid[2]) < abs(before[0] - before[2]));
    px_raster_release(dst);
    px_raster_release(cast);
}

static void test_average_uses_selection(void) {
    PxDocument *d = px_doc_new(8, 4, px_rgba(255, 0, 0, 255));
    for (int y = 0; y < 4; ++y)
        for (int x = 4; x < 8; ++x) memcpy(px_raster_at(d->layers[0].pixels, x, y), (uint8_t[4]){0, 0, 255, 255}, 4);
    PxRaster *original = px_raster_retain(d->layers[0].pixels);
    PxMask *m = px_mask_new(8, 4);
    px_mask_fill_rect(m, px_rect(2, 0, 4, 4)); /* duas colunas vermelhas e duas azuis */
    px_doc_apply_selection(d, m, PX_SEL_REPLACE);
    PxEffect e;
    px_effect_init(&e, PX_FX_AVERAGE);
    CHECK(px_effect_apply(d, 0, original, &e));
    const uint8_t *in = px_raster_at(d->layers[0].pixels, 3, 1), *out = px_raster_at(d->layers[0].pixels, 0, 1);
    CHECK(abs(in[0] - 128) <= 1 && in[1] == 0 && abs(in[2] - 128) <= 1); /* média da seleção */
    CHECK(out[0] == 255 && out[2] == 0);                                  /* fora dela nada muda */
    px_raster_release(original);
    px_doc_free(d);
}

static void test_noise_and_blur_filters(void) {
    /* poeira e riscos: um ponto branco isolado some */
    PxRaster *speck = px_raster_new_filled(9, 9, px_rgba(100, 100, 100, 255));
    memcpy(px_raster_at(speck, 4, 4), (uint8_t[4]){255, 255, 255, 255}, 4);
    PxEffect e;
    px_effect_init(&e, PX_FX_DUST_SCRATCHES);
    px_effect_set(&e, "threshold", 20);
    PxRaster *dst = run(&e, speck);
    CHECK(px_raster_at(dst, 4, 4)[0] == 100);
    px_raster_release(dst);
    px_raster_release(speck);

    /* desfoque de superfície: degrau forte fica, ruído fraco sai */
    PxRaster *step = px_raster_new(24, 8);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 24; ++x) {
            uint8_t v = (uint8_t)((x < 12 ? 40 : 210) + ((x + y) % 2 ? 4 : -4));
            memcpy(px_raster_at(step, x, y), (uint8_t[4]){v, v, v, 255}, 4);
        }
    px_effect_init(&e, PX_FX_SURFACE_BLUR);
    dst = run(&e, step);
    CHECK(abs(px_raster_at(dst, 11, 4)[0] - 40) <= 3 && abs(px_raster_at(dst, 12, 4)[0] - 210) <= 3);
    CHECK(abs(px_raster_at(dst, 5, 4)[0] - 40) <= 2 && abs(px_raster_at(dst, 6, 4)[0] - 40) <= 2);
    px_raster_release(dst);
    px_raster_release(step);
}

static void test_stylize_and_other_filters(void) {
    /* traçar contorno: a linha fica do lado de cima do nível, na fronteira */
    PxRaster *edge = px_raster_new(8, 3);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 8; ++x) {
            uint8_t v = x < 4 ? 0 : 255;
            memcpy(px_raster_at(edge, x, y), (uint8_t[4]){v, v, v, 255}, 4);
        }
    PxEffect e;
    px_effect_init(&e, PX_FX_TRACE_CONTOUR);
    PxRaster *dst = run(&e, edge);
    CHECK(px_raster_at(dst, 4, 1)[0] == 0 && px_raster_at(dst, 3, 1)[0] == 255 && px_raster_at(dst, 6, 1)[0] == 255);
    px_raster_release(dst);

    /* personalizado: peso 1 à direita do centro desloca a imagem */
    PxRaster *src = texture(12, 6, false);
    px_effect_init(&e, PX_FX_CUSTOM);
    px_effect_set(&e, "k12", 0);
    px_effect_set(&e, "k13", 1);
    dst = run(&e, src);
    CHECK(memcmp(px_raster_at(dst, 3, 2), px_raster_at(src, 4, 2), 3) == 0);
    CHECK(memcmp(px_raster_at(dst, 11, 2), px_raster_at(src, 11, 2), 3) == 0); /* borda repetida */
    px_raster_release(dst);

    /* meia-tinta: só 0 ou 255 */
    px_effect_init(&e, PX_FX_MEZZOTINT);
    for (int type = 0; type < 10; ++type) {
        px_effect_set(&e, "type", (float)type);
        dst = run(&e, src);
        bool binary = true;
        for (size_t i = 0; i < px_raster_bytes(dst); ++i)
            if (i % 4 != 3 && dst->data[i] != 0 && dst->data[i] != 255) binary = false;
        CHECK(binary);
        px_raster_release(dst);
    }

    /* reflexo de lente soma em modo Tela: nunca escurece */
    px_effect_init(&e, PX_FX_LENS_FLARE);
    dst = run(&e, src);
    bool brighter = true;
    for (size_t i = 0; i < px_raster_bytes(dst); ++i) brighter = brighter && dst->data[i] >= src->data[i];
    CHECK(brighter);
    px_raster_release(dst);
    px_raster_release(src);

    /* meio-tom: branco cobre a célula toda, preto não tem ponto */
    PxRaster *white = px_raster_new_filled(20, 20, px_rgba(255, 255, 255, 255));
    PxRaster *black = px_raster_new_filled(20, 20, px_rgba(0, 0, 0, 255));
    px_effect_init(&e, PX_FX_COLOR_HALFTONE);
    PxRaster *w2 = run(&e, white), *b2 = run(&e, black);
    CHECK(max_difference(white, w2) <= 5 && max_difference(black, b2) == 0);
    px_raster_release(w2);
    px_raster_release(b2);
    px_raster_release(white);
    px_raster_release(black);

    /* desentrelaçar: a linha eliminada copia a de cima */
    PxRaster *lines = px_raster_new(4, 6);
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 4; ++x) {
            uint8_t v = (uint8_t)(y * 40);
            memcpy(px_raster_at(lines, x, y), (uint8_t[4]){v, v, v, 255}, 4);
        }
    px_effect_init(&e, PX_FX_DEINTERLACE);
    dst = run(&e, lines);
    CHECK(px_raster_at(dst, 1, 1)[0] == 0 && px_raster_at(dst, 1, 3)[0] == 80 && px_raster_at(dst, 1, 2)[0] == 80);
    px_effect_set(&e, "create", 1);
    px_raster_release(dst);
    dst = run(&e, lines);
    CHECK(px_raster_at(dst, 1, 3)[0] == 120); /* média de 80 e 160 */
    px_raster_release(dst);
    px_raster_release(lines);

    /* NTSC: o vermelho puro passa do limite e perde crominância */
    PxRaster *red = px_raster_new_filled(2, 2, px_rgba(255, 0, 0, 255));
    px_effect_init(&e, PX_FX_NTSC_COLORS);
    dst = run(&e, red);
    CHECK(px_raster_at(dst, 0, 0)[0] < 255);
    px_raster_release(dst);
    px_raster_release(red);
}

/* ---------------------------------------------------------------------------
 * Projeto .opx versão 6
 * ------------------------------------------------------------------------- */

static void test_apx_wide_adjustment(void) {
    PxDocument *d = px_doc_new(6, 5, px_rgba(10, 200, 30, 255));
    PxEffect fx;
    px_effect_init(&fx, PX_FX_LEVELS); /* até 8 parâmetros: continua na versão 3 */
    CHECK(px_doc_add_adjustment(d, &fx) >= 0);
    uint8_t *data = NULL;
    size_t size = 0;
    CHECK(px_opx_encode(d, &data, &size) && data[4] == 3);
    free(data);

    px_effect_init(&fx, PX_FX_CHANNEL_MIXER);
    px_effect_set(&fx, "blue_red", 55); /* índice > 8: só cabe na versão 6 */
    px_effect_set(&fx, "monochrome", 1);
    int index = px_doc_add_adjustment(d, &fx);
    CHECK(index >= 0);
    CHECK(px_opx_encode(d, &data, &size) && data[4] == 6);
    char err[256] = "";
    PxDocument *r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        CHECK(r->layers[index].adjustment && px_effect_equal(r->layers[index].adjustment, d->layers[index].adjustment));
        CHECK(px_effect_get(r->layers[index].adjustment, "blue_red") == 55.0f);
        px_doc_free(r);
    }
    for (size_t cut = 0; cut < size; cut += 7) { /* truncado em qualquer ponto: recusa sem travar */
        PxDocument *bad = px_opx_decode(data, cut, err, sizeof err);
        CHECK(bad == NULL);
        if (bad) px_doc_free(bad);
    }
    data[4] = 7; /* versão mais nova que a do programa */
    CHECK(px_opx_decode(data, size, err, sizeof err) == NULL);
    free(data);
    px_doc_free(d);
}

int main(void) {
    run_test("leva 4: alcance declarado cobre o efeito", test_declared_reach_is_enough);
    run_test("leva 4: valores neutros", test_neutral_values);
    run_test("leva 4: imagem uniforme sobrevive", test_uniform_image_survives);
    run_test("leva 4: ajustes", test_adjustments);
    run_test("leva 4: Média usa a seleção", test_average_uses_selection);
    run_test("leva 4: ruído e desfoque", test_noise_and_blur_filters);
    run_test("leva 4: estilização, outros e vídeo", test_stylize_and_other_filters);
    run_test("leva 4: .opx versão 6", test_apx_wide_adjustment);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
