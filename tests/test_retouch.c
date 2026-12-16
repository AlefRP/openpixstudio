/* Leva 3 (especificacao/18): ponta, pressão, suavização, retoque e recuperação. */
#include "test.h"
#include "core/px_heal.h"
#include "editor/commands.h"
#include "editor/edit_ops.h"

#include <stdlib.h>
#include <string.h>

int g_checks, g_failures;

static const PxColor8 CLEAR = {0, 0, 0, 0};

static PxBrush brush(float size, float hardness) {
    PxBrush b;
    px_brush_init(&b, size, hardness);
    b.spacing = 0.1f;
    return b;
}

static uint8_t *at(PxDocument *d, int x, int y) {
    PxLayer *l = &d->layers[d->active];
    return px_raster_at(l->pixels, x - l->x, y - l->y);
}

static void fill(PxDocument *d, int x0, int y0, int w, int h, PxColor8 c) {
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) {
            uint8_t *p = at(d, x, y);
            p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = c.a;
        }
}

static PxColor8 gray(uint8_t v) { return px_rgba(v, v, v, 255); }

/* ---------------------------------------------------------------------------
 * Ponta, pressão e suavização
 * ------------------------------------------------------------------------- */

static void test_tip_shape(void) {
    PxDocument *d = px_doc_new(40, 40, CLEAR);
    PxBrush b = brush(20, 1);
    b.roundness = 0.25f; /* eixo maior 10 px, menor 2,5 px */
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, px_rgba(255, 0, 0, 255)));
    px_stroke_to(&s, d, 20, 20);
    CHECK(at(d, 27, 19)[3] == 255); /* ao longo do eixo maior (horizontal) */
    CHECK(at(d, 19, 27)[3] == 0);   /* fora do eixo menor */
    px_stroke_end(&s);

    PxDocument *e = px_doc_new(40, 40, CLEAR);
    b.angle = 90; /* anti-horário: o eixo maior fica vertical */
    CHECK(px_stroke_begin(&s, e, &b, PX_PAINT_BRUSH, px_rgba(255, 0, 0, 255)));
    px_stroke_to(&s, e, 20, 20);
    CHECK(at(e, 19, 27)[3] == 255);
    CHECK(at(e, 27, 19)[3] == 0);
    px_stroke_end(&s);
    px_doc_free(d);
    px_doc_free(e);
}

static void test_pressure(void) {
    PxDocument *d = px_doc_new(60, 20, CLEAR);
    PxBrush b = brush(20, 1);
    b.pressure_size = true;
    b.min_size = 0.2f; /* pressão zero: raio de 2 px */
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, px_rgba(0, 0, 0, 255)));
    px_stroke_to_pressure(&s, d, 10, 10, 0.0f);
    CHECK(at(d, 10, 10)[3] == 255);
    CHECK(at(d, 15, 10)[3] == 0);
    px_stroke_end(&s);
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, px_rgba(0, 0, 0, 255)));
    px_stroke_to_pressure(&s, d, 40, 10, 1.0f);
    CHECK(at(d, 45, 10)[3] == 255);
    px_stroke_end(&s);

    PxDocument *o = px_doc_new(20, 20, CLEAR);
    PxBrush c = brush(10, 1);
    c.pressure_opacity = true;
    CHECK(px_stroke_begin(&s, o, &c, PX_PAINT_BRUSH, px_rgba(0, 0, 0, 255)));
    px_stroke_to_pressure(&s, o, 10, 10, 0.5f);
    CHECK_NEAR(at(o, 10, 10)[3], 128, 2);
    px_stroke_end(&s);

    PxDocument *n = px_doc_new(20, 20, CLEAR);
    CHECK(px_stroke_begin(&s, n, &b, PX_PAINT_BRUSH, px_rgba(0, 0, 0, 255)));
    px_stroke_to_pressure(&s, n, 10, 10, NAN); /* NaN conta como pressão cheia */
    CHECK(at(n, 15, 10)[3] == 255);
    px_stroke_end(&s);
    px_doc_free(d);
    px_doc_free(o);
    px_doc_free(n);
}

static void test_smoothing(void) {
    PxDocument *d = px_doc_new(60, 20, CLEAR);
    PxBrush b = brush(4, 1);
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, px_rgba(0, 0, 0, 255)));
    px_stroke_set_lag(&s, 10);
    px_stroke_to(&s, d, 10.5f, 10.5f);
    CHECK(at(d, 10, 10)[3] == 255);
    px_stroke_to(&s, d, 18.5f, 10.5f); /* dentro do raio: a ponta não sai do lugar */
    CHECK(at(d, 14, 10)[3] == 0);
    px_stroke_to(&s, d, 30.5f, 10.5f); /* anda só o que passa do raio: até 20,5 */
    CHECK(at(d, 20, 10)[3] == 255);
    CHECK(at(d, 26, 10)[3] == 0);
    px_stroke_catch_up(&s, d);
    CHECK(at(d, 30, 10)[3] == 255);
    px_stroke_end(&s);
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Retoque
 * ------------------------------------------------------------------------- */

static void test_formulas(void) {
    CHECK_NEAR(px_tone_weight(PX_TONE_MIDTONES, 0.5f), 1.0, 1e-6);
    CHECK_NEAR(px_tone_weight(PX_TONE_SHADOWS, 0.0f), 1.0, 1e-6);
    CHECK_NEAR(px_tone_weight(PX_TONE_SHADOWS, 1.0f), 0.0, 1e-6);
    CHECK_NEAR(px_tone_weight(PX_TONE_HIGHLIGHTS, 1.0f), 1.0, 1e-6);
    float g[3] = {0.5f, 0.5f, 0.5f};
    px_dodge_burn_rgb(g, 0.5f, PX_TONE_MIDTONES, false);
    CHECK_NEAR(g[0], 0.75, 1e-5);
    float k[3] = {0.5f, 0.5f, 0.5f};
    px_dodge_burn_rgb(k, 0.5f, PX_TONE_MIDTONES, true);
    CHECK_NEAR(k[1], 0.25, 1e-5);
    float black[3] = {0, 0, 0};
    px_dodge_burn_rgb(black, 1.0f, PX_TONE_HIGHLIGHTS, false);
    CHECK_NEAR(black[2], 0.0, 1e-6);
    float red[3] = {1, 0, 0};
    px_sponge_rgb(red, 1.0f, false);
    CHECK_NEAR(red[0], 0.299, 1e-5);
    CHECK_NEAR(red[1], 0.299, 1e-5);
    float neutral[3] = {0.4f, 0.4f, 0.4f};
    px_sponge_rgb(neutral, 1.0f, true);
    CHECK_NEAR(neutral[0], 0.4, 1e-6);
    float warm[3] = {0.6f, 0.4f, 0.4f};
    px_sponge_rgb(warm, 0.5f, true);
    CHECK(warm[0] > 0.6f && warm[1] < 0.4f);

    PxBrush b;
    px_brush_init(&b, 10, 1);
    b.angle = NAN;
    b.roundness = 7;
    b.smoothing = -1;
    PxBrush c = px_brush_clamped(&b);
    CHECK(c.angle == 0 && c.roundness == 1 && c.smoothing == 0);
    b.angle = 270;
    CHECK_NEAR(px_brush_clamped(&b).angle, -90, 1e-4);
}

static void test_dodge_burn_stroke(void) {
    PxDocument *d = px_doc_new(20, 10, px_rgba(128, 128, 128, 200));
    d->selection = px_mask_new(20, 10);
    for (int y = 0; y < 10; ++y) memset(d->selection->data + y * 20, 255, 10); /* metade esquerda */
    PxBrush b = brush(30, 1);
    b.opacity = 0.5f;
    PxPaintOptions o = {.range = PX_TONE_MIDTONES};
    PxStroke s;
    CHECK(px_stroke_begin_ex(&s, d, &b, PX_PAINT_DODGE, px_rgba(0, 0, 0, 255), &o));
    px_stroke_to(&s, d, 10, 5);
    px_stroke_to(&s, d, 10, 5);
    CHECK_NEAR(at(d, 5, 5)[0], 191, 2); /* 1 − (1 − 0,5)·(1 − 0,5) */
    CHECK(at(d, 5, 5)[3] == 200);       /* o alfa não muda */
    CHECK(at(d, 15, 5)[0] == 128);      /* fora da seleção */
    CHECK(s.changed);
    px_stroke_end(&s);

    PxDocument *e = px_doc_new(20, 10, gray(128));
    CHECK(px_stroke_begin_ex(&s, e, &b, PX_PAINT_BURN, px_rgba(0, 0, 0, 255), &o));
    px_stroke_to(&s, e, 10, 5);
    CHECK_NEAR(at(e, 10, 5)[0], 64, 2);
    px_stroke_end(&s);

    PxDocument *f = px_doc_new(20, 10, px_rgba(200, 60, 60, 255));
    PxPaintOptions sponge = {.range = PX_TONE_MIDTONES};
    b.opacity = 1.0f;
    CHECK(px_stroke_begin_ex(&s, f, &b, PX_PAINT_SPONGE, px_rgba(0, 0, 0, 255), &sponge));
    px_stroke_to(&s, f, 10, 5);
    CHECK_NEAR(at(f, 10, 5)[0], at(f, 10, 5)[1], 1); /* dessaturado */
    px_stroke_end(&s);
    px_doc_free(d);
    px_doc_free(e);
    px_doc_free(f);
}

static void test_blur_sharpen(void) {
    PxDocument *d = px_doc_new(30, 20, gray(0));
    fill(d, 15, 0, 15, 20, gray(255));
    PxBrush b = brush(40, 1);
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BLUR, gray(0)));
    px_stroke_to(&s, d, 15, 10);
    CHECK(at(d, 14, 10)[0] > 0 && at(d, 14, 10)[0] < 128);
    CHECK(at(d, 15, 10)[0] < 255 && at(d, 15, 10)[0] > 128);
    CHECK(at(d, 2, 10)[0] == 0); /* longe da borda o plano continua plano */
    CHECK(at(d, 14, 10)[3] == 255);
    int once = at(d, 14, 10)[0];
    px_stroke_to(&s, d, 19, 10); /* o próximo carimbo (4 px adiante) também cobre a borda: acumula */
    CHECK(at(d, 14, 10)[0] > once);
    px_stroke_end(&s);

    PxDocument *e = px_doc_new(30, 20, gray(100));
    fill(e, 15, 0, 15, 20, gray(150));
    CHECK(px_stroke_begin(&s, e, &b, PX_PAINT_SHARPEN, gray(0)));
    px_stroke_to(&s, e, 15, 10);
    CHECK(at(e, 14, 10)[0] < 100);
    CHECK(at(e, 15, 10)[0] > 150);
    CHECK(at(e, 3, 10)[0] == 100);
    px_stroke_end(&s);
    px_doc_free(d);
    px_doc_free(e);
}

static void test_smudge(void) {
    PxDocument *d = px_doc_new(40, 20, px_rgba(255, 0, 0, 255));
    fill(d, 20, 0, 20, 20, px_rgba(0, 0, 255, 255));
    PxBrush b = brush(8, 1);
    b.opacity = 0.8f;
    b.spacing = 0.25f;
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_SMUDGE, gray(0)));
    px_stroke_to(&s, d, 14, 10);
    CHECK(!s.changed); /* o primeiro carimbo só recolhe a cor */
    px_stroke_to(&s, d, 26, 10);
    CHECK(at(d, 22, 10)[0] > 60); /* o vermelho foi arrastado para o azul */
    CHECK(s.changed);
    px_stroke_end(&s);

    PxDocument *f = px_doc_new(20, 20, gray(255));
    PxPaintOptions finger = {.range = PX_TONE_MIDTONES, .finger = true};
    CHECK(px_stroke_begin_ex(&s, f, &b, PX_PAINT_SMUDGE, px_rgba(0, 200, 0, 255), &finger));
    px_stroke_to(&s, f, 10, 10);
    CHECK(at(f, 10, 10)[1] > at(f, 10, 10)[0]);
    px_stroke_end(&s);
    px_doc_free(d);
    px_doc_free(f);
}

/* ---------------------------------------------------------------------------
 * Recuperação
 * ------------------------------------------------------------------------- */

/* Funções lineares são harmônicas: o preenchimento suave precisa reproduzi-las. */
static void test_heal_harmonic(void) {
    const int w = 220, h = 220, cx = 110, cy = 110, radius = 80;
    PxRaster *base = px_raster_new_filled(w, h, CLEAR);
    float *weight = calloc((size_t)w * h, sizeof(float));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(base, x, y);
            bool inside = (x - cx) * (x - cx) + (y - cy) * (y - cy) <= radius * radius;
            p[0] = (uint8_t)x;
            p[1] = (uint8_t)y;
            p[2] = (uint8_t)((x + y) / 2);
            p[3] = 255;
            if (inside) { /* o conteúdo de dentro não pode influir */
                p[0] = 255, p[1] = 0, p[2] = 255;
                weight[(size_t)y * w + x] = 1.0f;
            }
        }
    PxRaster *dst = px_raster_clone(base);
    CHECK(px_heal_region(dst, base, (PxWeightMap){weight, px_rect(0, 0, w, h)}, px_rect(0, 0, w, h), false, 0, 0));
    int worst = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!weight[(size_t)y * w + x]) continue;
            const uint8_t *p = px_raster_at(dst, x, y);
            worst = px_maxi(worst, abs(p[0] - x));
            worst = px_maxi(worst, abs(p[1] - y));
            worst = px_maxi(worst, abs(p[2] - (x + y) / 2));
        }
    CHECK(worst <= 2);
    if (worst > 2) fprintf(stderr, "  erro máximo do preenchimento harmônico: %d\n", worst);

    /* tamanhos diferentes recusam sem tocar no destino */
    PxRaster *other = px_raster_new_filled(10, 11, CLEAR);
    CHECK(!px_heal_region(other, base, (PxWeightMap){weight, px_rect(0, 0, w, h)}, px_rect(0, 0, 10, 10), false, 0, 0));
    px_raster_release(other);
    px_raster_release(dst);
    px_raster_release(base);
    free(weight);
}

static uint8_t checker(int x, int y, int level) { return (uint8_t)(level + (((x + y) & 1) ? 10 : -10)); }

/* A amostra leva a textura; a correção leva o tom da borda. */
static void test_heal_with_source(void) {
    const int w = 80, h = 40;
    PxRaster *base = px_raster_new_filled(w, h, CLEAR);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t v = checker(x, y, x < 40 ? 50 : 200);
            uint8_t *p = px_raster_at(base, x, y);
            p[0] = p[1] = p[2] = v, p[3] = 255;
        }
    float weight[20 * 20];
    for (int i = 0; i < 400; ++i) weight[i] = 1.0f;
    PxRaster *dst = px_raster_clone(base);
    for (int y = 10; y < 30; ++y) /* estraga a área: só a amostra e a borda podem valer */
        for (int x = 10; x < 30; ++x) px_raster_at(base, x, y)[0] = 255;
    PxWeightMap map = {weight, px_rect(10, 10, 20, 20)};
    CHECK(px_heal_region(dst, base, map, px_rect(10, 10, 20, 20), true, 40, 0));
    double sum = 0;
    for (int y = 10; y < 30; ++y)
        for (int x = 10; x < 30; ++x) sum += px_raster_at(dst, x, y)[0];
    CHECK_NEAR(sum / 400.0, 50, 3);
    CHECK_NEAR(abs(px_raster_at(dst, 15, 15)[1] - px_raster_at(dst, 16, 15)[1]), 20, 4);
    px_raster_release(dst);
    px_raster_release(base);
}

static void test_spot_heal_stroke(void) {
    PxDocument *d = px_doc_new(100, 60, gray(100));
    fill(d, 70, 0, 30, 60, gray(240)); /* área diferente: não pode ser a escolhida */
    fill(d, 30, 28, 4, 4, gray(0));    /* a mancha */
    PxBrush b = brush(12, 1);
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_MARK, gray(0)));
    px_stroke_to(&s, d, 32, 30);
    CHECK(at(d, 31, 29)[0] > 0); /* a marca aparece enquanto se pinta */
    CHECK(px_stroke_heal(&s, d));
    CHECK(s.changed);
    int worst = 0;
    for (int y = 28; y < 32; ++y)
        for (int x = 30; x < 34; ++x) worst = px_maxi(worst, abs(at(d, x, y)[0] - 100));
    CHECK(worst <= 3);
    CHECK(at(d, 20, 30)[0] == 100); /* fora do traço nada muda */
    px_stroke_end(&s);

    /* procura direta: a vizinhança cinza ganha da clara */
    const PxRaster *pixels = d->layers[0].pixels;
    float spot[4 * 4];
    for (int i = 0; i < 16; ++i) spot[i] = 1.0f;
    int dx = 0, dy = 0;
    CHECK(px_heal_find_source(pixels, (PxWeightMap){spot, px_rect(60, 28, 4, 4)}, px_rect(60, 28, 4, 4), &dx, &dy));
    CHECK(60 + dx + 4 < 70);
    float none[1] = {0};
    CHECK(!px_heal_find_source(pixels, (PxWeightMap){none, px_rect(5, 5, 1, 1)}, px_rect(5, 5, 1, 1), &dx, &dy));
    px_doc_free(d);
}

static void test_patch(void) {
    PxDocument *d = px_doc_new(100, 60, gray(80));
    fill(d, 18, 28, 6, 6, gray(0));
    CHECK(!px_patch_selection(d, 40, 0, NULL)); /* sem seleção */
    d->selection = px_mask_new(100, 60);
    for (int y = 24; y < 38; ++y) memset(d->selection->data + y * 100 + 14, 255, 14);
    CHECK(!px_patch_selection(d, 0, 0, NULL));
    d->layers[0].locked = true;
    CHECK(!px_patch_selection(d, 40, 0, NULL));
    CHECK(at(d, 20, 30)[0] == 0);
    d->layers[0].locked = false;
    PxRect changed;
    CHECK(px_patch_selection(d, 40, 0, &changed));
    CHECK_NEAR(at(d, 20, 30)[0], 80, 2);
    CHECK(!px_rect_is_empty(changed));
    CHECK(!px_patch_selection(d, 40, 0, NULL)); /* já igual: nada muda, nenhum estado */
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Editor
 * ------------------------------------------------------------------------- */

static Session *setup(Editor *ed, int w, int h, PxColor8 background) {
    editor_init(ed, NULL);
    editor_new_document(ed, w, h, background, 72);
    Session *s = editor_session(ed);
    s->fit_pending = false;
    s->view.zoom = 1;
    s->view.pan_x = s->view.pan_y = 0;
    return s;
}

static void drag_line(Editor *ed, float x0, float y0, float x1, float y1, int mods) {
    editor_pointer_press(ed, x0, y0, ED_BUTTON_PRIMARY, mods);
    editor_pointer_move(ed, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, mods, true);
    editor_pointer_release(ed, x1, y1, ED_BUTTON_PRIMARY, mods);
}

static void test_editor_retouch(void) {
    Editor ed;
    Session *ses = setup(&ed, 40, 20, gray(128));
    CHECK(editor_key(&ed, 'O', 0) && ed.tool == TOOL_DODGE);
    CHECK(editor_key(&ed, 'O', 0) && ed.tool == TOOL_BURN);
    CHECK(editor_key(&ed, 'O', 0) && ed.tool == TOOL_SPONGE);
    CHECK(editor_key(&ed, 'R', 0) && ed.tool == TOOL_BLUR);
    CHECK(editor_key(&ed, 'R', 0) && ed.tool == TOOL_SHARPEN);
    CHECK(editor_key(&ed, 'R', 0) && ed.tool == TOOL_SMUDGE);
    CHECK(editor_key(&ed, 'J', 0) && ed.tool == TOOL_SPOT_HEAL);
    CHECK(editor_key(&ed, 'J', 0) && ed.tool == TOOL_HEAL);
    CHECK(editor_key(&ed, 'J', 0) && ed.tool == TOOL_PATCH);
    CHECK(editor_brush(&ed, TOOL_DODGE) == &ed.ts.dodge && editor_brush(&ed, TOOL_PATCH) == NULL);

    editor_set_tool(&ed, TOOL_DODGE);
    int count = ses->history.count;
    drag_line(&ed, 10, 10, 20, 10, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(at(ses->doc, 15, 10)[0] > 128);
    CHECK(command_run(&ed, CMD_UNDO));
    CHECK(at(ses->doc, 15, 10)[0] == 128);

    /* realces num documento preto: nada muda, nenhum estado e a camada fica como era */
    Editor dark;
    Session *black = setup(&dark, 40, 20, gray(0));
    editor_set_tool(&dark, TOOL_DODGE);
    dark.ts.tone_range = PX_TONE_HIGHLIGHTS;
    PxRaster *before = black->doc->layers[0].pixels;
    count = black->history.count;
    drag_line(&dark, 10, 10, 20, 10, 0);
    CHECK(black->history.count == count);
    CHECK(black->doc->layers[0].pixels == before);
    editor_free(&dark);

    /* máscara rápida e camada bloqueada recusam */
    count = ses->history.count;
    ses->quick_mask = true;
    drag_line(&ed, 10, 10, 20, 10, 0);
    CHECK(ses->history.count == count);
    CHECK(strstr(ed.status, "máscaras") != NULL);
    ses->quick_mask = false;
    ses->doc->layers[0].locked = true;
    drag_line(&ed, 10, 10, 20, 10, 0);
    CHECK(ses->history.count == count);
    ses->doc->layers[0].locked = false;

    /* esponja com as opções do editor */
    editor_set_tool(&ed, TOOL_SPONGE);
    fill(ses->doc, 0, 0, 40, 20, px_rgba(200, 60, 60, 255));
    session_commit(ses, "Fixture");
    ed.ts.sponge.opacity = 1.0f;
    drag_line(&ed, 18, 10, 20, 10, 0);
    CHECK(abs(at(ses->doc, 19, 10)[0] - at(ses->doc, 19, 10)[1]) < 140);
    editor_free(&ed);
}

static void test_editor_heal_tools(void) {
    Editor ed;
    Session *ses = setup(&ed, 100, 60, gray(100));
    fill(ses->doc, 30, 28, 4, 4, gray(0));
    session_commit(ses, "Fixture");
    editor_set_tool(&ed, TOOL_SPOT_HEAL);
    ed.ts.spot_heal = brush(12, 1);
    int count = ses->history.count;
    drag_line(&ed, 31.5f, 30, 32.5f, 30, 0);
    CHECK(ses->history.count == count + 1);
    CHECK_NEAR(at(ses->doc, 31, 29)[0], 100, 3);
    CHECK(command_run(&ed, CMD_UNDO));
    CHECK(at(ses->doc, 31, 29)[0] == 0);
    CHECK(command_run(&ed, CMD_REDO));

    /* pincel de recuperação: precisa de origem */
    editor_set_tool(&ed, TOOL_HEAL);
    ed.ts.heal = brush(8, 1);
    fill(ses->doc, 40, 10, 3, 3, gray(0));
    session_commit(ses, "Fixture");
    count = ses->history.count;
    drag_line(&ed, 41, 11, 42, 11, 0);
    CHECK(ses->history.count == count);
    CHECK(strstr(ed.status, "Alt+clique") != NULL);
    drag_line(&ed, 70, 11, 70, 11, ED_MOD_ALT);
    CHECK(ses->history.count == count);
    drag_line(&ed, 41, 11, 42, 11, 0);
    CHECK(ses->history.count == count + 1);
    CHECK_NEAR(at(ses->doc, 41, 11)[0], 100, 3);

    /* correção: precisa de seleção e de começar dentro dela */
    editor_set_tool(&ed, TOOL_PATCH);
    fill(ses->doc, 60, 45, 4, 4, gray(0));
    session_commit(ses, "Fixture");
    count = ses->history.count;
    drag_line(&ed, 61, 46, 31, 46, 0);
    CHECK(ses->history.count == count);
    CHECK(strstr(ed.status, "selecione") != NULL);
    ses->doc->selection = px_mask_new(100, 60);
    for (int y = 41; y < 53; ++y) memset(ses->doc->selection->data + y * 100 + 56, 255, 12);
    drag_line(&ed, 5, 5, 10, 5, 0); /* fora da seleção */
    CHECK(ses->history.count == count);
    drag_line(&ed, 61, 46, 31, 46, 0);
    CHECK(ses->history.count == count + 1);
    CHECK_NEAR(at(ses->doc, 61, 46)[0], 100, 3);
    editor_free(&ed);
}

static void test_editor_pressure(void) {
    Editor ed;
    Session *ses = setup(&ed, 60, 20, CLEAR);
    editor_set_tool(&ed, TOOL_BRUSH);
    ed.ts.brush = brush(20, 1);
    ed.ts.brush.pressure_size = true;
    ed.ts.brush.min_size = 0.1f;
    editor_set_pressure(&ed, 0.0f);
    drag_line(&ed, 10.5f, 10.5f, 10.5f, 10.5f, 0);
    CHECK(at(ses->doc, 10, 10)[3] == 255);
    CHECK(at(ses->doc, 15, 10)[3] == 0);
    editor_set_pressure(&ed, 2.0f); /* fora da faixa: pressão cheia */
    CHECK(ed.pointer_pressure == 1.0f);
    drag_line(&ed, 40.5f, 10.5f, 40.5f, 10.5f, 0);
    CHECK(at(ses->doc, 45, 10)[3] == 255);
    editor_free(&ed);
}

int main(void) {
    test_tip_shape();
    test_pressure();
    test_smoothing();
    test_formulas();
    test_dodge_burn_stroke();
    test_blur_sharpen();
    test_smudge();
    test_heal_harmonic();
    test_heal_with_source();
    test_spot_heal_stroke();
    test_patch();
    test_editor_retouch();
    test_editor_heal_tools();
    test_editor_pressure();
    printf("Retoque: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
