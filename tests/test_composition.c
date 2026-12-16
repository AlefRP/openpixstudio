/*
 * test_composition.c — leva 2 (especificacao/17-camadas-e-documento.md): máscara
 * de recorte, camadas de preenchimento, formato .opx versão 4, transformação por
 * quatro cantos, pintura em máscara, máscara rápida, guias, encaixe e canais alfa.
 *
 * Executável próprio: `ctest -R openpixstudio_composition_tests`.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "core/px_fill.h"
#include "core/px_style.h"
#include "core/px_transform.h"
#include "editor/edit_compose.h"
#include "editor/edit_document.h"
#include "editor/edit_layer_mask.h"
#include "editor/edit_ops.h"
#include "editor/edit_selection.h"
#include "editor/edit_transform.h"
#include "editor/session.h"
#include "io/px_io.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

static const char *last_label(const Session *s) { return s->history.entries[s->history.current].label; }

static void fill_rect(PxRaster *r, PxRect area, PxColor8 c) {
    for (int y = area.y; y < area.y + area.h; ++y)
        for (int x = area.x; x < area.x + area.w; ++x) memcpy(px_raster_at(r, x, y), &c, 4);
}

static const uint8_t *at(const PxRaster *r, int x, int y) { return px_raster_at(r, x, y); }

/* ---------------------------------------------------------------------------
 * Oráculo do cache de limites do PxMask: varredura completa da máscara.
 * ------------------------------------------------------------------------- */

static bool ref_bounds(const PxMask *m, PxRect *out) {
    int x0 = m->width, y0 = m->height, x1 = -1, y1 = -1;
    for (int y = 0; y < m->height; ++y)
        for (int x = 0; x < m->width; ++x)
            if (m->data[(size_t)y * m->width + x]) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    if (x1 < 0) return false;
    *out = px_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    return true;
}

/* Contorno por varredura da máscara inteira, como a referência de test_core.c. */
static int ref_outline(const PxMask *m, float **segments) {
    const int W = m->width, H = m->height;
    int count = 0, cap = 64;
    float *xy = px_malloc((size_t)cap * 4u * sizeof(float));
#define REF_IN(x, y) ((x) >= 0 && (y) >= 0 && (x) < W && (y) < H && m->data[(size_t)(y) * W + (x)] >= 128)
#define REF_PUSH(a, b, c, d_)                                                                                          \
    do {                                                                                                               \
        if (count == cap) xy = px_realloc(xy, (size_t)(cap *= 2) * 4u * sizeof(float));                                \
        float *s_ = xy + (size_t)count++ * 4u;                                                                         \
        s_[0] = (float)(a), s_[1] = (float)(b), s_[2] = (float)(c), s_[3] = (float)(d_);                                \
    } while (0)
    for (int y = 0; y <= H; ++y) {
        int run = -1;
        for (int x = 0; x <= W; ++x) {
            bool edge = x < W && REF_IN(x, y - 1) != REF_IN(x, y);
            if (edge && run < 0) run = x;
            if (!edge && run >= 0) {
                REF_PUSH(run, y, x, y);
                run = -1;
            }
        }
    }
    int *start = px_malloc((size_t)(W + 1) * sizeof(int));
    for (int x = 0; x <= W; ++x) start[x] = -1;
    for (int y = 0; y <= H; ++y)
        for (int x = 0; x <= W; ++x) {
            bool edge = y < H && REF_IN(x - 1, y) != REF_IN(x, y);
            if (edge && start[x] < 0) start[x] = y;
            if (!edge && start[x] >= 0) {
                REF_PUSH(x, start[x], x, y);
                start[x] = -1;
            }
        }
#undef REF_PUSH
#undef REF_IN
    free(start);
    *segments = xy;
    return count;
}

/* Limites, "vazia" e contorno (inclusive em cache) têm de bater com a varredura completa. */
static void check_mask_cache(const PxMask *m) {
    PxRect got = {0}, want = {0};
    const bool has = px_mask_bounds(m, &got);
    const bool want_has = ref_bounds(m, &want);
    CHECK(has == want_has);
    CHECK(px_mask_is_empty(m) == !want_has);
    if (has && want_has) CHECK(got.x == want.x && got.y == want.y && got.w == want.w && got.h == want.h);
    PxRect again = {0};
    CHECK(px_mask_bounds(m, &again) == want_has);
    if (want_has) CHECK(again.x == want.x && again.y == want.y && again.w == want.w && again.h == want.h);
    float *a = NULL, *b = NULL;
    const int na = px_mask_outline(m, &a), nb = ref_outline(m, &b);
    CHECK(na == nb);
    if (na == nb && na > 0) CHECK(memcmp(a, b, (size_t)na * 4u * sizeof(float)) == 0);
    free(a);
    free(b);
}

static void check_selection_cache(const PxDocument *d) {
    PxRect got = {0}, want = {0};
    const bool has = px_doc_selection_bounds(d, &got);
    const bool want_has = d->selection && ref_bounds(d->selection, &want);
    CHECK(has == want_has);
    if (has && want_has) CHECK(got.x == want.x && got.y == want.y && got.w == want.w && got.h == want.h);
    if (d->selection) check_mask_cache(d->selection);
}

/* Editor com um documento w × h de fundo branco, zoom 1 e área = imagem. */
static void setup(Editor *ed, int w, int h) {
    editor_init(ed, NULL);
    editor_set_viewport(ed, (float)w, (float)h);
    editor_new_document(ed, w, h, px_rgba(255, 255, 255, 255), 72);
    Session *s = editor_session(ed);
    s->view.zoom = 1.0f;
    s->view.pan_x = s->view.pan_y = 0.0f;
    s->fit_pending = false;
}

static void gesture(Editor *ed, float x0, float y0, float x1, float y1) {
    editor_pointer_press(ed, x0, y0, ED_BUTTON_PRIMARY, 0);
    for (int i = 1; i <= 6; ++i) {
        float t = (float)i / 6.0f;
        editor_pointer_move(ed, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 0, true);
    }
    editor_pointer_release(ed, x1, y1, ED_BUTTON_PRIMARY, 0);
}

/* ---------------------------------------------------------------------------
 * Máscara de recorte
 * ------------------------------------------------------------------------- */

/* Documento transparente 10 × 4: base vermelha só na metade esquerda e camada azul inteira recortada. */
static PxDocument *clip_document(void) {
    PxDocument *d = px_doc_new(10, 4, px_rgba(0, 0, 0, 0));
    PxRaster *red = px_raster_new(10, 4);
    fill_rect(red, px_rect(0, 0, 5, 4), px_rgba(255, 0, 0, 255));
    px_doc_add_layer_with_pixels(d, red, 0, 0, "Base");
    px_doc_add_layer_with_pixels(d, px_raster_new_filled(10, 4, px_rgba(0, 0, 255, 255)), 0, 0, "Recortada");
    d->layers[2].clipped = true;
    return d;
}

static void test_clipping_mask(void) {
    PxDocument *d = clip_document();
    CHECK(px_doc_clip_base(d, 2) == 1 && px_doc_is_clip_base(d, 1) && !px_doc_is_clip_base(d, 2));
    CHECK(px_doc_has_structure(d) && px_doc_validate_structure(d));
    PxRaster *flat = px_composite(d);
    CHECK(at(flat, 2, 1)[2] == 255 && at(flat, 2, 1)[0] == 0 && at(flat, 2, 1)[3] == 255); /* azul dentro da base */
    CHECK(at(flat, 7, 1)[3] == 0);                                                       /* fora dela, nada */
    px_raster_release(flat);

    d->layers[1].opacity = 0.5f; /* as recortadas herdam a opacidade da base */
    flat = px_composite(d);
    CHECK(abs(at(flat, 2, 1)[3] - 128) <= 1 && at(flat, 2, 1)[2] == 255);
    px_raster_release(flat);
    d->layers[1].opacity = 1.0f;

    d->layers[1].visible = false; /* base oculta esconde o grupo inteiro */
    flat = px_composite(d);
    CHECK(at(flat, 2, 1)[3] == 0 && at(flat, 7, 1)[3] == 0);
    px_raster_release(flat);
    d->layers[1].visible = true;

    /* ajuste recortado: inverte só onde a base existe, nunca o que está abaixo dela */
    d->layers[0].pixels = (px_raster_release(d->layers[0].pixels), px_raster_new_filled(10, 4, px_rgba(255, 255, 255, 255)));
    PxEffect invert;
    px_effect_init(&invert, PX_FX_INVERT);
    d->active = 1;
    int adj = px_doc_add_adjustment(d, &invert);
    d->layers[adj].clipped = true;
    d->layers[adj + 1].visible = false; /* a camada azul subiu uma posição com o ajuste novo */
    CHECK(px_doc_clip_base(d, adj) == 1 && px_doc_clip_base(d, adj + 1) == 1);
    flat = px_composite(d);
    CHECK(at(flat, 2, 1)[0] == 0 && at(flat, 2, 1)[1] == 255 && at(flat, 2, 1)[2] == 255); /* vermelho → ciano */
    CHECK(at(flat, 7, 1)[0] == 255 && at(flat, 7, 1)[1] == 255);                             /* fundo intocado */
    px_raster_release(flat);
    px_doc_free(d);

    /* mesclar a recortada na base aplica o recorte */
    d = clip_document();
    CHECK(px_doc_merge_down(d, 2));
    CHECK(d->layer_count == 2 && !d->layers[1].clipped);
    CHECK(at(d->layers[1].pixels, 2, 1)[2] == 255 && at(d->layers[1].pixels, 7, 1)[3] == 0);
    px_doc_free(d);

    /* pelo editor: um estado por operação; soltar no meio solta as de cima */
    Editor ed;
    setup(&ed, 10, 4);
    Session *s = editor_session(&ed);
    edit_layer_new(&ed);
    edit_layer_new(&ed);
    edit_layer_new(&ed);
    int states = s->history.count;
    CHECK(!edit_layer_set_clipped(&ed, 0, true)); /* nada abaixo do fundo */
    CHECK(edit_layer_set_clipped(&ed, 2, true) && edit_layer_set_clipped(&ed, 3, true));
    CHECK(s->history.count == states + 2 && strcmp(last_label(s), "Criar máscara de recorte") == 0);
    CHECK(edit_layer_set_clipped(&ed, 2, false));
    CHECK(!s->doc->layers[2].clipped && !s->doc->layers[3].clipped);
    s->doc->layers[1].locked = true;
    CHECK(!edit_layer_set_clipped(&ed, 1, true));
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Camadas de preenchimento
 * ------------------------------------------------------------------------- */

static void test_fill_layers(void) {
    PxFillSpec solid, gradient;
    px_fill_spec_default(&solid, PX_FILL_SOLID, px_rgba(200, 10, 20, 255), px_rgba(255, 255, 255, 255));
    px_fill_spec_default(&gradient, PX_FILL_GRADIENT, px_rgba(0, 0, 0, 255), px_rgba(255, 255, 255, 255));
    gradient.angle = 0.0f; /* da esquerda (preto) para a direita (branco) */
    CHECK(px_fill_spec_valid(&solid) && px_fill_spec_valid(&gradient));

    PxDocument *d = px_doc_new(8, 4, px_rgba(255, 255, 255, 255));
    int i = px_doc_add_fill_layer(d, &solid, NULL);
    CHECK(i == 1 && d->layers[i].kind == PX_LAYER_FILL && d->layers[i].pixels->width == 8);
    CHECK(at(d->layers[i].pixels, 7, 3)[0] == 200 && at(d->layers[i].pixels, 0, 0)[3] == 255);
    CHECK(!px_layer_accepts_pixels(&d->layers[i]) && !px_doc_has_structure(d));
    px_doc_resize_canvas(d, 12, 6, 1, 1); /* continua cobrindo a tela */
    CHECK(d->layers[i].x <= 0 && d->layers[i].y <= 0);
    PxRaster *flat = px_composite(d);
    CHECK(at(flat, 0, 0)[0] == 200 && at(flat, 11, 5)[0] == 200);
    px_raster_release(flat);

    CHECK(px_doc_set_fill(d, i, &gradient));
    flat = px_composite(d);
    CHECK(at(flat, 0, 2)[0] < 30 && at(flat, 11, 2)[0] > 225);
    px_raster_release(flat);
    gradient.reverse = true;
    CHECK(px_doc_set_fill(d, i, &gradient));
    flat = px_composite(d);
    CHECK(at(flat, 0, 2)[0] > 225 && at(flat, 11, 2)[0] < 30);
    px_raster_release(flat);

    PxFillSpec bad = solid;
    bad.scale = 0.0f;
    CHECK(px_doc_add_fill_layer(d, &bad, NULL) < 0 && !px_doc_set_fill(d, i, &bad));
    bad = solid;
    bad.color[1] = NAN;
    CHECK(!px_fill_spec_valid(&bad));
    px_doc_free(d);

    /* pelo editor: seleção vira máscara, histórico, rasterizar, pintura recusada */
    Editor ed;
    setup(&ed, 10, 10);
    Session *s = editor_session(&ed);
    edit_select_all(&ed);
    PxMask *m = px_mask_new(10, 10);
    px_mask_fill_rect(m, px_rect(0, 0, 5, 10));
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    int states = s->history.count;
    CHECK(edit_fill_layer_add(&ed, &solid));
    const PxLayer *l = px_doc_active_layer(s->doc);
    CHECK(l->kind == PX_LAYER_FILL && l->mask && px_mask_get(l->mask, 2, 2) == 255 && px_mask_get(l->mask, 8, 2) == 0);
    CHECK(s->history.count == states + 1 && strcmp(last_label(s), "Nova camada de preenchimento") == 0);
    CHECK(!edit_fill_layer_set(&ed, s->doc->active, &solid)); /* nada muda: nenhum estado novo */
    CHECK(edit_fill_layer_set(&ed, s->doc->active, &gradient) && strcmp(last_label(s), "Editar preenchimento") == 0);
    CHECK(!editor_require_unlocked(&ed));
    CHECK(edit_layer_rasterize(&ed));
    l = px_doc_active_layer(s->doc);
    CHECK(l->kind == PX_LAYER_RASTER && !l->fill && editor_require_unlocked(&ed));
    edit_undo(&ed);
    CHECK(px_doc_active_layer(s->doc)->kind == PX_LAYER_FILL);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Formato .opx versão 4
 * ------------------------------------------------------------------------- */

static void test_project_v4(void) {
    PxDocument *d = clip_document();
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_GRADIENT, px_rgba(10, 20, 30, 255), px_rgba(200, 100, 50, 128));
    spec.gradient = PX_GRADIENT_RADIAL;
    spec.angle = 33.0f;
    spec.scale = 1.5f;
    spec.reverse = true;
    int fill = px_doc_add_fill_layer(d, &spec, "Degradê");
    CHECK(px_doc_add_guide(d, true, 3.5f) == 0 && px_doc_add_guide(d, false, -12.0f) == 1);
    PxMask *channel = px_mask_new(10, 4);
    px_mask_fill_rect(channel, px_rect(1, 1, 3, 2));
    CHECK(px_doc_add_channel(d, "Recorte ação", channel) == 0);

    uint8_t *data;
    size_t size;
    char err[256] = "";
    CHECK(px_opx_encode(d, &data, &size) && data[4] == 4);
    PxDocument *r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        CHECK(r->layer_count == d->layer_count && r->layers[2].clipped && !r->layers[1].clipped);
        const PxLayer *f = &r->layers[fill];
        CHECK(f->kind == PX_LAYER_FILL && f->fill && f->fill->gradient == PX_GRADIENT_RADIAL && f->fill->reverse);
        CHECK_NEAR(f->fill->angle, 33.0, 1e-6);
        CHECK_NEAR(f->fill->scale, 1.5, 1e-6);
        CHECK_NEAR(f->fill->color2[3], 128.0 / 255.0, 1e-6);
        CHECK(r->guide_count == 2 && r->guides[0].vertical && !r->guides[1].vertical);
        CHECK_NEAR(r->guides[0].position, 3.5, 1e-6);
        CHECK(r->channel_count == 1 && strcmp(r->channels[0].name, "Recorte ação") == 0);
        CHECK(px_mask_get(r->channels[0].mask, 2, 1) == 255 && px_mask_get(r->channels[0].mask, 6, 1) == 0);
        px_doc_free(r);
    }
    for (size_t cut = 0; cut < size; cut += size / 23 + 1) { /* qualquer truncamento falha sem travar */
        PxDocument *bad = px_opx_decode(data, cut, err, sizeof err);
        CHECK(bad == NULL);
        px_doc_free(bad);
    }
    free(data);
    px_doc_free(d);

    /* documento sem nada disso continua na versão mais antiga possível */
    d = px_doc_new(4, 4, px_rgba(1, 2, 3, 255));
    CHECK(px_opx_encode(d, &data, &size) && data[4] == 1);
    free(data);
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Quatro cantos
 * ------------------------------------------------------------------------- */

static PxQuad quad_of(const double v[8]) {
    PxQuad q;
    for (int i = 0; i < 4; ++i) {
        q.x[i] = v[i * 2];
        q.y[i] = v[i * 2 + 1];
    }
    return q;
}

static void test_quad_warp(void) {
    PxRaster *src = px_raster_new_filled(4, 2, px_rgba(10, 200, 30, 255));
    PxRaster *out = NULL;
    PxRect b;
    const double same[8] = {0, 0, 4, 0, 4, 2, 0, 2};
    PxQuad q = quad_of(same);
    CHECK(px_raster_warp(src, &q, PX_TRANSFORM_SMOOTH, &out, &b) == PX_TRANSFORM_OK);
    CHECK(out && b.x == 0 && b.y == 0 && b.w == 4 && b.h == 2 && memcmp(out->data, src->data, 4 * 4 * 2) == 0);
    px_raster_release(out);

    const double skew[8] = {2, 0, 6, 0, 4, 2, 0, 2}; /* paralelogramo: inclinar */
    q = quad_of(skew);
    CHECK(px_raster_warp(src, &q, PX_TRANSFORM_SMOOTH, &out, &b) == PX_TRANSFORM_OK && b.w == 6 && b.h == 2);
    CHECK(at(out, 0, 0)[3] == 0 && at(out, 3, 1)[3] == 255);
    px_raster_release(out);

    PxRaster *big = px_raster_new_filled(20, 20, px_rgba(9, 9, 9, 255));
    const double trapezoid[8] = {5, 0, 15, 0, 20, 20, 0, 20}; /* perspectiva */
    q = quad_of(trapezoid);
    CHECK(px_raster_warp(big, &q, PX_TRANSFORM_SMOOTH, &out, &b) == PX_TRANSFORM_OK);
    CHECK(at(out, 10, 10)[3] == 255 && at(out, 0, 0)[3] == 0 && at(out, 19, 0)[3] == 0);
    px_raster_release(out);
    px_raster_release(big);

    const double bowtie[8] = {0, 0, 4, 2, 4, 0, 0, 2}, flat[8] = {0, 0, 4, 0, 4, 0, 0, 2};
    const double huge[8] = {0, 0, PX_MAX_DIM + 1, 0, PX_MAX_DIM + 1, 10, 0, 10};
    q = quad_of(bowtie);
    CHECK(px_raster_warp(src, &q, PX_TRANSFORM_SMOOTH, &out, &b) == PX_TRANSFORM_INVALID && out == NULL);
    q = quad_of(flat);
    CHECK(px_quad_bounds(&q, &b) == PX_TRANSFORM_INVALID);
    q = quad_of(huge);
    CHECK(px_quad_bounds(&q, &b) == PX_TRANSFORM_TOO_LARGE);
    px_raster_release(src);

    /* pelo editor: a máscara acompanha, um estado, identidade e bloqueio não mudam nada */
    Editor ed;
    setup(&ed, 20, 20);
    Session *s = editor_session(&ed);
    edit_layer_new(&ed);
    PxLayer *l = px_doc_active_layer(s->doc);
    fill_rect(l->pixels, px_rect(0, 0, 20, 20), px_rgba(0, 0, 0, 255));
    CHECK(edit_layer_mask_add(&ed, PX_MASK_REVEAL_ALL));
    int states = s->history.count;
    const double identity[8] = {0, 0, 20, 0, 20, 20, 0, 20};
    CHECK(edit_layer_transform_quad(&ed, identity) && s->history.count == states);
    CHECK(!edit_layer_transform_quad(&ed, bowtie) && s->history.count == states);
    CHECK(edit_layer_transform_quad(&ed, trapezoid) && s->history.count == states + 1);
    l = px_doc_active_layer(s->doc);
    CHECK(l->mask && l->mask->width == l->pixels->width && l->mask->height == l->pixels->height);
    CHECK(strcmp(last_label(s), "Transformar camada") == 0);
    PxRaster *preview = edit_layer_transform_quad_preview(&ed, identity);
    CHECK(preview && preview->width == 20);
    px_raster_release(preview);
    l->locked = true;
    CHECK(!edit_layer_transform_quad(&ed, identity) && s->history.count == states + 1);
    l->locked = false;

    /* seleção: o retângulo dela vai para os cantos pedidos */
    PxMask *m = px_mask_new(20, 20);
    px_mask_fill_rect(m, px_rect(2, 2, 4, 4));
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    const double moved[8] = {7, 3, 11, 3, 11, 7, 7, 7};
    CHECK(edit_selection_transform_quad(&ed, moved));
    PxRect sel;
    CHECK(px_doc_selection_bounds(s->doc, &sel) && sel.x == 7 && sel.y == 3 && sel.w == 4 && sel.h == 4);
    CHECK(strcmp(last_label(s), "Transformar seleção") == 0);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Pintura em máscara e máscara rápida
 * ------------------------------------------------------------------------- */

static void test_mask_painting(void) {
    Editor ed;
    setup(&ed, 30, 20);
    Session *s = editor_session(&ed);
    edit_layer_new(&ed);
    CHECK(!edit_paint_target(&ed, SESSION_TARGET_MASK)); /* sem máscara, sem alvo de máscara */
    CHECK(edit_layer_mask_add(&ed, PX_MASK_REVEAL_ALL));
    CHECK(edit_paint_target(&ed, SESSION_TARGET_MASK) && edit_effective_paint_target(&ed) == SESSION_TARGET_MASK);
    PxRaster *before = px_raster_retain(px_doc_active_layer(s->doc)->pixels);
    editor_set_tool(&ed, TOOL_BRUSH);
    ed.ts.brush.size = 6;
    ed.ts.fg = px_rgba(0, 0, 0, 255); /* preto esconde */
    gesture(&ed, 5, 10, 25, 10);
    const PxLayer *l = px_doc_active_layer(s->doc);
    CHECK(px_mask_get(l->mask, 15, 10) < 20 && px_mask_get(l->mask, 15, 2) == 255);
    CHECK(l->pixels == before); /* os pixels não foram tocados */
    CHECK(strcmp(last_label(s), "Pintar máscara") == 0);
    px_raster_release(before);

    /* com seleção, o traço na máscara fica dentro dela */
    PxMask *left = px_mask_new(30, 20);
    px_mask_fill_rect(left, px_rect(0, 0, 10, 20));
    px_doc_apply_selection(s->doc, left, PX_SEL_REPLACE);
    gesture(&ed, 2, 16, 28, 16);
    l = px_doc_active_layer(s->doc);
    CHECK(px_mask_get(l->mask, 5, 16) < 20 && px_mask_get(l->mask, 20, 16) == 255);
    edit_deselect(&ed);

    /* máscara rápida: o pincel pinta a seleção, sem tocar em camada nenhuma */
    CHECK(edit_paint_target(&ed, SESSION_TARGET_PIXELS));
    CHECK(edit_quick_mask(&ed, true) && !edit_quick_mask(&ed, true));
    PxRaster *pixels = px_raster_retain(px_doc_active_layer(s->doc)->pixels);
    gesture(&ed, 5, 4, 25, 4);
    CHECK(s->doc->selection && px_mask_get(s->doc->selection, 15, 4) < 20 &&
          px_mask_get(s->doc->selection, 15, 15) == 255);
    CHECK(px_doc_active_layer(s->doc)->pixels == pixels && strcmp(last_label(s), "Máscara rápida") == 0);
    px_raster_release(pixels);
    CHECK(edit_quick_mask(&ed, false) && s->doc->selection != NULL);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Guias, encaixe e canais
 * ------------------------------------------------------------------------- */

static void test_guides_and_snap(void) {
    Editor ed;
    setup(&ed, 100, 60);
    Session *s = editor_session(&ed);
    int states = s->history.count;
    CHECK(edit_guide_add(&ed, true, 40.0f) && strcmp(last_label(s), "Nova guia") == 0);
    CHECK(!edit_guide_add(&ed, true, NAN) && s->history.count == states + 1);
    CHECK(edit_guide_move(&ed, 0, 42.0f) && !edit_guide_move(&ed, 0, 42.0f) && !edit_guide_move(&ed, 5, 1.0f));

    /* letreiro: o canto solto a 4 px da guia encaixa nela; sem encaixe, não */
    editor_set_tool(&ed, TOOL_MARQUEE_RECT);
    gesture(&ed, 10, 10, 38, 30);
    PxRect b;
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 10 && b.x + b.w == 42);
    ed.prefs.snap = false;
    gesture(&ed, 10, 10, 38, 30);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x + b.w == 38);
    ed.prefs.snap = true;
    ed.prefs.snap_grid = true;
    ed.prefs.grid_step = 25;
    ed.prefs.snap_guides = false;
    gesture(&ed, 10, 10, 47, 30);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x + b.w == 50); /* linha da grade em 50 */

    /* guias acompanham o giro da imagem e saem com o desfazer */
    edit_rotate(&ed, 1);
    CHECK(s->doc->guide_count == 1 && !s->doc->guides[0].vertical);
    CHECK_NEAR(s->doc->guides[0].position, 42.0, 1e-6);
    edit_undo(&ed);
    CHECK(s->doc->guides[0].vertical);
    CHECK(edit_guide_remove(&ed, 0) && s->doc->guide_count == 0);
    CHECK(!edit_guides_clear(&ed));
    edit_undo(&ed);
    CHECK(s->doc->guide_count == 1 && edit_guides_clear(&ed) && strcmp(last_label(s), "Limpar guias") == 0);
    editor_free(&ed);
}

static void test_channels(void) {
    Editor ed;
    setup(&ed, 20, 10);
    Session *s = editor_session(&ed);
    CHECK(!edit_channel_save(&ed, -1, PX_SEL_REPLACE, "Vazio")); /* sem seleção */
    PxMask *m = px_mask_new(20, 10);
    px_mask_fill_rect(m, px_rect(2, 2, 6, 6));
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    CHECK(edit_channel_save(&ed, -1, PX_SEL_REPLACE, "Janela") && s->doc->channel_count == 1);
    CHECK(strcmp(s->doc->channels[0].name, "Janela") == 0 && strcmp(last_label(s), "Salvar seleção") == 0);
    edit_deselect(&ed);
    CHECK(edit_channel_load(&ed, 0, PX_SEL_REPLACE, false));
    PxRect b;
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 2 && b.w == 6);
    CHECK(edit_channel_load(&ed, 0, PX_SEL_REPLACE, true)); /* negativo: tudo menos a janela */
    CHECK(px_mask_get(s->doc->selection, 4, 4) == 0 && px_mask_get(s->doc->selection, 15, 4) == 255);
    /* somar ao canal o que está selecionado agora */
    CHECK(edit_channel_save(&ed, 0, PX_SEL_ADD, NULL));
    CHECK(px_mask_get(s->doc->channels[0].mask, 4, 4) == 255 && px_mask_get(s->doc->channels[0].mask, 15, 4) == 255);
    CHECK(edit_channel_rename(&ed, 0, "Tudo") && strcmp(s->doc->channels[0].name, "Tudo") == 0);
    CHECK(!edit_channel_load(&ed, 3, PX_SEL_REPLACE, false));
    edit_crop_to_selection(&ed); /* canais acompanham o corte */
    CHECK(s->doc->channels[0].mask->width == s->doc->width);
    CHECK(edit_channel_delete(&ed, 0) && s->doc->channel_count == 0);
    edit_undo(&ed);
    CHECK(s->doc->channel_count == 1);
    check_selection_cache(s->doc);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Cache de limites da seleção: cada operação invalida/atualiza o cache e os
 * limites e o contorno continuam iguais aos da varredura completa.
 * ------------------------------------------------------------------------- */

static void test_selection_bounds_cache(void) {
    Editor ed;
    setup(&ed, 40, 30);
    ed.prefs.snap = false;
    Session *s = editor_session(&ed);
    PxRect b = {0};

    check_selection_cache(s->doc); /* sem seleção */
    edit_select_all(&ed);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 0 && b.y == 0 && b.w == 40 && b.h == 30);
    check_selection_cache(s->doc);
    edit_deselect(&ed);
    CHECK(!px_doc_selection_bounds(s->doc, &b));
    check_selection_cache(s->doc);

    editor_set_tool(&ed, TOOL_MARQUEE_RECT);
    gesture(&ed, 5, 4, 15, 12);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 5 && b.y == 4 && b.w == 10 && b.h == 8);
    check_selection_cache(s->doc);

    CHECK(edit_selection_expand(&ed, 2.0f));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 3 && b.y == 2 && b.w == 14 && b.h == 12);
    check_selection_cache(s->doc);
    CHECK(edit_selection_contract(&ed, 1.0f));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 4 && b.y == 3 && b.w == 12 && b.h == 10);
    check_selection_cache(s->doc);
    CHECK(edit_selection_feather(&ed, 1.5f));
    check_selection_cache(s->doc);
    CHECK(edit_selection_border(&ed, 2.0f));
    check_selection_cache(s->doc);
    CHECK(edit_selection_smooth(&ed, 1.0f));
    check_selection_cache(s->doc);
    CHECK(edit_selection_contract(&ed, 20.0f)); /* encolher até sumir: seleção vira NULL */
    CHECK(s->doc->selection == NULL && !px_doc_selection_bounds(s->doc, &b));
    check_selection_cache(s->doc);

    edit_select_all(&ed);
    check_selection_cache(s->doc);
    edit_invert_selection(&ed); /* tudo menos tudo: vazia */
    CHECK(s->doc->selection == NULL && !px_doc_selection_bounds(s->doc, &b));
    check_selection_cache(s->doc);

    gesture(&ed, 5, 4, 15, 12);
    check_selection_cache(s->doc);
    edit_invert_selection(&ed);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 0 && b.y == 0 && b.w == 40 && b.h == 30);
    check_selection_cache(s->doc);
    edit_deselect(&ed);
    check_selection_cache(s->doc);
    CHECK(edit_selection_can_reselect(&ed) && edit_selection_reselect(&ed));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 0 && b.y == 0 && b.w == 40 && b.h == 30);
    check_selection_cache(s->doc);

    /* Canais: salvar/carregar/inverter e desfazer/refazer trocam a máscara ativa. */
    edit_deselect(&ed);
    gesture(&ed, 6, 7, 16, 15);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 6 && b.y == 7 && b.w == 10 && b.h == 8);
    CHECK(edit_channel_save(&ed, -1, PX_SEL_REPLACE, "Janela"));
    edit_deselect(&ed);
    CHECK(edit_channel_load(&ed, 0, PX_SEL_REPLACE, false));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 6 && b.y == 7 && b.w == 10 && b.h == 8);
    check_selection_cache(s->doc);
    CHECK(edit_channel_load(&ed, 0, PX_SEL_REPLACE, true));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 0 && b.y == 0 && b.w == 40 && b.h == 30);
    check_selection_cache(s->doc);
    edit_undo(&ed);
    check_selection_cache(s->doc);
    edit_undo(&ed);
    check_selection_cache(s->doc);
    edit_redo(&ed);
    check_selection_cache(s->doc);

    /* Máscara de camada: criar da seleção, inverter, preencher e carregar como seleção. */
    edit_deselect(&ed);
    gesture(&ed, 6, 7, 16, 15);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 6 && b.y == 7 && b.w == 10 && b.h == 8);
    edit_layer_new(&ed);
    CHECK(edit_layer_mask_add(&ed, PX_MASK_FROM_SELECTION));
    PxMask *lm = s->doc->layers[s->doc->active].mask;
    CHECK(lm != NULL);
    check_mask_cache(lm);
    edit_deselect(&ed);
    CHECK(edit_layer_mask_to_selection(&ed));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 6 && b.y == 7 && b.w == 10 && b.h == 8);
    check_selection_cache(s->doc);
    CHECK(edit_layer_mask_invert(&ed));
    lm = s->doc->layers[s->doc->active].mask;
    check_mask_cache(lm);
    edit_deselect(&ed);
    CHECK(edit_layer_mask_to_selection(&ed));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 0 && b.y == 0 && b.w == 40 && b.h == 30);
    check_selection_cache(s->doc);
    CHECK(edit_layer_mask_fill(&ed, 0));
    lm = s->doc->layers[s->doc->active].mask;
    check_mask_cache(lm);
    edit_deselect(&ed);
    CHECK(edit_layer_mask_to_selection(&ed) && s->doc->selection == NULL);
    check_selection_cache(s->doc);
    edit_undo(&ed); /* volta à máscara vazia e seleção nula */
    check_selection_cache(s->doc);
    editor_free(&ed);
}

static void test_selection_bounds_geometry(void) {
    Editor ed;
    setup(&ed, 40, 30);
    ed.prefs.snap = false;
    Session *s = editor_session(&ed);
    PxRect b = {0};

    editor_set_tool(&ed, TOOL_MARQUEE_RECT);
    gesture(&ed, 5, 4, 15, 12);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 5 && b.y == 4 && b.w == 10 && b.h == 8);
    check_selection_cache(s->doc);

    edit_rotate(&ed, 1);
    CHECK(s->doc->width == 30 && s->doc->height == 40);
    check_selection_cache(s->doc);
    edit_flip(&ed, true);
    check_selection_cache(s->doc);
    edit_resize_canvas(&ed, 44, 44, 2, 2);
    CHECK(s->doc->width == 44 && s->doc->height == 44);
    check_selection_cache(s->doc);

    const double quad[8] = {10, 10, 20, 10, 20, 20, 10, 20};
    CHECK(edit_selection_transform_quad(&ed, quad));
    PxRect tb = {0};
    CHECK(px_doc_selection_bounds(s->doc, &tb));
    CHECK(tb.x >= 9 && tb.x <= 11 && tb.y >= 9 && tb.y <= 11 && tb.w >= 8 && tb.w <= 11 && tb.h >= 8 && tb.h <= 11);
    check_selection_cache(s->doc);

    edit_crop_to_selection(&ed);
    CHECK(s->doc->width == tb.w && s->doc->height == tb.h);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 0 && b.y == 0 && b.w == tb.w && b.h == tb.h);
    check_selection_cache(s->doc);

    edit_resize_image(&ed, 20, 16, PX_RESAMPLE_BILINEAR);
    CHECK(s->doc->selection == NULL && !px_doc_selection_bounds(s->doc, &b));
    check_selection_cache(s->doc);

    edit_undo(&ed); /* volta à imagem cortada com a seleção transformada */
    CHECK(s->doc->width == tb.w && s->doc->height == tb.h);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 0 && b.y == 0 && b.w == tb.w && b.h == tb.h);
    check_selection_cache(s->doc);
    edit_undo(&ed); /* desfaz o corte: seleção de novo no documento 44 x 44 */
    CHECK(s->doc->width == 44 && s->doc->height == 44);
    check_selection_cache(s->doc);
    edit_redo(&ed);
    check_selection_cache(s->doc);
    editor_free(&ed);
}

static void test_selection_mask_paint_bounds(void) {
    Editor ed;
    setup(&ed, 30, 20);
    ed.prefs.snap = false;
    Session *s = editor_session(&ed);
    PxRect b = {0};

    editor_set_tool(&ed, TOOL_MARQUEE_RECT);
    gesture(&ed, 3, 3, 7, 7);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 3 && b.y == 3 && b.w == 4 && b.h == 4);
    check_selection_cache(s->doc);

    /* Máscara rápida: pintar preto encolhe os limites; pintar branco os expande. */
    CHECK(edit_quick_mask(&ed, true));
    editor_set_tool(&ed, TOOL_BRUSH);
    ed.ts.brush.size = 2.0f;
    ed.ts.fg = px_rgba(0, 0, 0, 255);
    gesture(&ed, 3.5f, 3.5f, 6.5f, 3.5f); /* apaga a linha de cima da janela 4 x 4 */
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 3 && b.y == 4 && b.w == 4 && b.h == 3);
    check_selection_cache(s->doc);

    ed.ts.brush.size = 4.0f;
    ed.ts.fg = px_rgba(255, 255, 255, 255);
    gesture(&ed, 20.5f, 10.5f, 24.5f, 10.5f);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 3 && b.y == 4 && b.x + b.w >= 22 && b.y + b.h > 11);
    check_selection_cache(s->doc);
    CHECK(edit_quick_mask(&ed, false));

    edit_undo(&ed);
    check_selection_cache(s->doc);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 3 && b.y == 4 && b.w == 4 && b.h == 3);
    edit_redo(&ed);
    check_selection_cache(s->doc);

    /* Máscara de camada pintada com o pincel (alvo máscara): o cache do alvo invalida. */
    edit_deselect(&ed);
    edit_layer_new(&ed);
    CHECK(edit_layer_mask_add(&ed, PX_MASK_HIDE_ALL));
    PxMask *lm = s->doc->layers[s->doc->active].mask;
    CHECK(lm != NULL && px_mask_is_empty(lm));
    check_mask_cache(lm);
    CHECK(edit_paint_target(&ed, SESSION_TARGET_MASK));
    editor_set_tool(&ed, TOOL_BRUSH);
    ed.ts.brush.size = 6.0f;
    ed.ts.fg = px_rgba(255, 255, 255, 255);
    gesture(&ed, 10, 10, 14, 10);
    lm = s->doc->layers[s->doc->active].mask;
    check_mask_cache(lm);
    CHECK(px_mask_bounds(lm, &b) && b.x >= 7 && b.y >= 6 && b.x + b.w <= 17 && b.y + b.h >= 12);
    const PxRect lb = b;
    CHECK(edit_paint_target(&ed, SESSION_TARGET_PIXELS));
    CHECK(edit_layer_mask_to_selection(&ed));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == lb.x && b.y == lb.y && b.w == lb.w && b.h == lb.h);
    check_selection_cache(s->doc);

    edit_deselect(&ed);
    CHECK(edit_layer_mask_fill(&ed, 255));
    lm = s->doc->layers[s->doc->active].mask;
    check_mask_cache(lm);
    CHECK(px_mask_bounds(lm, &b) && b.x == 0 && b.y == 0 && b.w == 30 && b.h == 20);
    CHECK(edit_layer_mask_invert(&ed));
    lm = s->doc->layers[s->doc->active].mask;
    check_mask_cache(lm);
    CHECK(px_mask_is_empty(lm));
    CHECK(edit_layer_mask_to_selection(&ed) && s->doc->selection == NULL);
    check_selection_cache(s->doc);

    /* Desfazer atravessa estados que compartilham as máscaras do histórico. */
    edit_undo(&ed);
    check_mask_cache(s->doc->layers[s->doc->active].mask);
    edit_undo(&ed);
    lm = s->doc->layers[s->doc->active].mask;
    check_mask_cache(lm);
    CHECK(px_mask_bounds(lm, &b) && b.x == 0 && b.y == 0 && b.w == 30 && b.h == 20);
    edit_undo(&ed);
    lm = s->doc->layers[s->doc->active].mask;
    check_mask_cache(lm);
    CHECK(px_mask_bounds(lm, &b) && b.x == lb.x && b.y == lb.y && b.w == lb.w && b.h == lb.h);
    edit_undo(&ed);
    check_selection_cache(s->doc);
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == lb.x && b.y == lb.y && b.w == lb.w && b.h == lb.h);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Oráculo de composição: região == recorte da composição completa
 * ------------------------------------------------------------------------- */

/* Próximo valor do LCG (seed = seed * 1664525 + 1013904223) em [0, n). Usa os
 * bits altos: os baixos de um LCG têm período curto. */
static uint32_t oracle_range(uint32_t *s, uint32_t n) {
    *s = *s * 1664525u + 1013904223u;
    return (*s >> 8) % n;
}

/*
 * Oráculo de px_composite_region(): compor qualquer região do documento tem de
 * ser byte a byte idêntico ao recorte correspondente da composição completa
 * (px_composite). Trava o contrato contra otimizações futuras de composição por
 * região: o resultado de um retângulo depende só dele, nunca de quanto do
 * documento foi composto junto.
 */
static void expect_regions_match_full(PxDocument *d, uint32_t seed) {
    PxRaster *full = px_composite(d);
    CHECK(full != NULL);
    if (!full) return;
    const PxRect doc = px_doc_rect(d);

    /* Casos fixos: o documento inteiro, os quatro cantos, um 1×1 no meio e
     * retângulos que passam das bordas (um deles inteiramente fora). */
    const PxRect fixed[] = {
        doc,
        px_rect(0, 0, 1, 1),
        px_rect(doc.w - 1, 0, 1, 1),
        px_rect(0, doc.h - 1, 1, 1),
        px_rect(doc.w - 1, doc.h - 1, 1, 1),
        px_rect(doc.w / 2, doc.h / 2, 1, 1),
        px_rect(-5, -5, 10, 10),             /* canto de fora */
        px_rect(doc.w - 4, doc.h - 4, 9, 9), /* sai pela direita e por baixo */
        px_rect(-20, doc.h / 3, 30, 5),      /* metade fora à esquerda */
        px_rect(doc.w - 8, -7, 16, 12),      /* sai por cima e pela direita */
        px_rect(-doc.w - 5, 0, 4, 4),        /* totalmente fora: nada a comparar */
    };

    uint32_t s = seed;
    for (size_t i = 0; i < PX_ARRAY_LEN(fixed) + 192; ++i) {
        PxRect r;
        if (i < PX_ARRAY_LEN(fixed)) {
            r = fixed[i];
        } else {
            /* posições de -4 até além da borda; tamanhos: 1×1, pequenos (2..8),
             * médios e quase o documento inteiro (podendo cruzar a borda) */
            uint32_t pick = oracle_range(&s, 10u);
            r.x = (int)oracle_range(&s, (uint32_t)(doc.w + 8)) - 4;
            r.y = (int)oracle_range(&s, (uint32_t)(doc.h + 8)) - 4;
            if (pick == 0u) { /* 1×1 */
                r.w = 1;
                r.h = 1;
            } else if (pick <= 4u) { /* pequenos */
                r.w = 2 + (int)oracle_range(&s, 7u);
                r.h = 2 + (int)oracle_range(&s, 7u);
            } else if (pick <= 7u) { /* médios */
                r.w = 1 + (int)oracle_range(&s, (uint32_t)doc.w);
                r.h = 1 + (int)oracle_range(&s, (uint32_t)doc.h);
            } else { /* quase o documento inteiro */
                r.w = doc.w - 1 + (int)oracle_range(&s, 3u);
                r.h = doc.h - 1 + (int)oracle_range(&s, 3u);
            }
        }
        PxRect clip = px_rect_intersect(r, doc);
        if (px_rect_is_empty(clip)) continue; /* região fora do documento: não há o que conferir */

        size_t stride = (size_t)r.w * 4u;
        uint8_t *buf = malloc(stride * (size_t)r.h);
        CHECK(buf != NULL);
        if (!buf) continue;
        memset(buf, 0, stride * (size_t)r.h);
        px_composite_region(d, r, buf, stride);
        for (int row = 0; row < clip.h; ++row) /* o recorte sai de (0,0) do buffer */
            CHECK(memcmp(buf + (size_t)row * stride, at(full, clip.x, clip.y + row), (size_t)clip.w * 4u) == 0);
        free(buf);
    }
    px_raster_release(full);
}

/* Documento 61×47 (ímpar de propósito): camadas comuns com modos variados, uma
 * com máscara aleatória e um grupo com uma camada recortada dentro. */
static void test_regions_match_full_plain_and_groups(void) {
    PxDocument *d = px_doc_new(61, 47, px_rgba(0, 0, 0, 0));

    PxRaster *red = px_raster_new(61, 47);
    fill_rect(red, px_rect(4, 6, 37, 21), px_rgba(220, 40, 40, 255));
    int i_red = px_doc_add_layer_with_pixels(d, red, 0, 0, "Vermelha");
    d->layers[i_red].opacity = 0.5f;
    d->layers[i_red].blend = PX_BLEND_MULTIPLY;

    PxRaster *blue = px_raster_new(61, 47);
    fill_rect(blue, px_rect(20, 15, 35, 26), px_rgba(40, 80, 220, 255));
    int i_blue = px_doc_add_layer_with_pixels(d, blue, -3, 2, "Azul deslocada");
    d->layers[i_blue].blend = PX_BLEND_SCREEN; /* opacidade 1.0 */

    PxRaster *green = px_raster_new(61, 47);
    fill_rect(green, px_rect(0, 30, 25, 12), px_rgba(30, 200, 90, 180));
    int i_green = px_doc_add_layer_with_pixels(d, green, 0, 0, "Verde");
    d->layers[i_green].opacity = 0.5f;
    d->layers[i_green].blend = PX_BLEND_DISSOLVE; /* depende da posição do pixel */

    /* camada com máscara aleatória do tamanho do raster */
    int i_masked = px_doc_add_layer_with_pixels(d, px_raster_new_filled(61, 47, px_rgba(250, 200, 20, 255)), 5, -4, "Mascarada");
    PxLayer *masked = &d->layers[i_masked];
    masked->mask = px_mask_new(61, 47);
    uint32_t s = 777u;
    for (size_t k = 0; k < (size_t)61 * 47u; ++k) masked->mask->data[k] = (uint8_t)oracle_range(&s, 256u);
    masked->mask_enabled = true; /* sem máscara seria Normal a opacidade total */

    /* grupo: px_doc_group_layer agrupa uma camada e torna o grupo ativo; a camada
     * seguinte é criada já dentro dele */
    PxRaster *base_g = px_raster_new(61, 47);
    fill_rect(base_g, px_rect(8, 20, 30, 18), px_rgba(150, 60, 220, 255));
    int i_base = px_doc_add_layer_with_pixels(d, base_g, 0, 0, "Do grupo");
    int group = px_doc_group_layer(d, i_base);
    CHECK(group > 0);
    PxRaster *clip_g = px_raster_new(61, 47);
    fill_rect(clip_g, px_rect(24, 12, 28, 22), px_rgba(255, 255, 255, 200));
    int i_clip = px_doc_add_layer_with_pixels(d, clip_g, 0, 0, "Recortada do grupo");
    CHECK(d->layers[i_clip].parent_id == d->layers[group].id);
    d->layers[i_clip].clipped = true; /* recorta na irmã abaixo, dentro do grupo */

    CHECK(px_doc_validate_structure(d));
    expect_regions_match_full(d, 1234);
    px_doc_free(d);
}

/* Ajustes: um pontual pela API e, presos direto na camada (a API recusa
 * filtros), um global (equalização) e um espacial (desfoque gaussiano). */
static void test_regions_match_full_adjustments(void) {
    PxDocument *d = px_doc_new(53, 31, px_rgba(20, 40, 70, 255)); /* fundo colorido */
    PxRaster *spots = px_raster_new(53, 31);
    fill_rect(spots, px_rect(5, 4, 18, 12), px_rgba(230, 180, 30, 255));
    fill_rect(spots, px_rect(30, 18, 16, 9), px_rgba(120, 30, 160, 200));
    fill_rect(spots, px_rect(22, 9, 25, 17), px_rgba(30, 190, 170, 255));
    px_doc_add_layer_with_pixels(d, spots, 0, 0, "Manchas");

    PxEffect lv;
    px_effect_init(&lv, PX_FX_LEVELS);
    px_effect_set(&lv, "in_black", 10.0f);
    px_effect_set(&lv, "gamma", 0.8f);
    CHECK(px_doc_add_adjustment(d, &lv) >= 0);

    /* filtro espacial: não passa por px_doc_add_adjustment(), vai preso à camada */
    PxEffect fx;
    px_effect_init(&fx, PX_FX_GAUSSIAN_BLUR);
    px_effect_set(&fx, "radius", 3.0f);
    int ai = px_doc_add_layer(d, "Desfoque");
    PxLayer *l = &d->layers[ai];
    l->kind = PX_LAYER_ADJUSTMENT;
    l->adjustment = malloc(sizeof *l->adjustment);
    *l->adjustment = fx;

    /* filtro global: idem, preso direto na camada */
    px_effect_init(&fx, PX_FX_EQUALIZE);
    ai = px_doc_add_layer(d, "Equalizar");
    l = &d->layers[ai];
    l->kind = PX_LAYER_ADJUSTMENT;
    l->adjustment = malloc(sizeof *l->adjustment);
    *l->adjustment = fx;

    CHECK(px_doc_validate_structure(d));
    expect_regions_match_full(d, 987);
    px_doc_free(d);
}

/*
 * Área suja com estrutura (session_invalidate): pintar um retângulo sob um desfoque, sob
 * uma camada com sombra deslocada ou dentro de um grupo suja só o retângulo mais o halo
 * da composição; recompor só essa área (como qx_pixels) tem de dar a composição completa.
 * Com um ajuste não local (equalizar), o documento inteiro.
 */
static void repaint_and_compare(Session *s, int layer, PxRect area, PxColor8 color, bool expect_all) {
    PxRaster *cache = px_composite(s->doc);
    PxRect dirty;
    bool all;
    session_take_dirty(s, &dirty, &all);
    PxLayer *l = &s->doc->layers[layer];
    px_raster_make_unique(&l->pixels);
    fill_rect(l->pixels,
              px_rect_intersect(px_rect(area.x - l->x, area.y - l->y, area.w, area.h),
                                px_rect(0, 0, l->pixels->width, l->pixels->height)),
              color);
    session_invalidate(s, area);
    CHECK(session_take_dirty(s, &dirty, &all));
    CHECK(all == expect_all);
    if (!all) {
        CHECK(px_rect_is_empty(px_rect_intersect(dirty, area)) == false);
        CHECK(dirty.w < s->doc->width || dirty.h < s->doc->height); /* não virou o documento */
    }
    PxRect redo = px_rect_intersect(all ? px_doc_rect(s->doc) : dirty, px_doc_rect(s->doc));
    px_composite_region(s->doc, redo, px_raster_at(cache, redo.x, redo.y), (size_t)s->doc->width * 4u);
    PxRaster *full = px_composite(s->doc);
    bool same = memcmp(cache->data, full->data, px_raster_bytes(full)) == 0;
    for (int y = 0; !same && y < full->height; ++y)
        for (int x = 0; x < full->width; ++x)
            if (memcmp(px_raster_at(cache, x, y), px_raster_at(full, x, y), 4) != 0) {
                printf("  área (%d,%d %dx%d), suja (%d,%d %dx%d): difere em (%d,%d)\n", area.x, area.y, area.w, area.h,
                       redo.x, redo.y, redo.w, redo.h, x, y);
                y = full->height;
                break;
            }
    CHECK(same);
    px_raster_release(full);
    px_raster_release(cache);
}

static void test_dirty_area_with_structure(void) {
    PxDocument *d = px_doc_new(160, 120, px_rgba(20, 40, 70, 255));
    PxRaster *base = px_raster_new(160, 120);
    fill_rect(base, px_rect(10, 10, 60, 50), px_rgba(230, 180, 30, 255));
    int painted = px_doc_add_layer_with_pixels(d, base, 0, 0, "Pintada");
    /* sombra deslocada 6 px numa camada de cima */
    int shadowed = px_doc_add_layer_with_pixels(d, px_raster_new(160, 120), 0, 0, "Com sombra");
    PxLayerStyle style;
    px_style_init(&style);
    style.fx[PX_STYLE_DROP_SHADOW].enabled = true;
    style.fx[PX_STYLE_DROP_SHADOW].size = 3;
    style.fx[PX_STYLE_DROP_SHADOW].distance = 6;
    style.fx[PX_STYLE_DROP_SHADOW].angle = 45;
    CHECK(px_doc_set_style(d, shadowed, &style));
    /* desfoque espacial preso numa camada de ajuste por cima de tudo */
    PxEffect fx;
    px_effect_init(&fx, PX_FX_GAUSSIAN_BLUR);
    px_effect_set(&fx, "radius", 3.0f);
    int ai = px_doc_add_layer(d, "Desfoque");
    d->layers[ai].kind = PX_LAYER_ADJUSTMENT;
    d->layers[ai].adjustment = malloc(sizeof *d->layers[ai].adjustment);
    *d->layers[ai].adjustment = fx;
    CHECK(px_doc_validate_structure(d) && px_doc_has_structure(d) && px_composite_halo(d) > 0);

    Session *s = session_new(1, d, NULL, "Estrutura", "Novo");
    repaint_and_compare(s, painted, px_rect(100, 70, 12, 9), px_rgba(200, 30, 60, 255), false);
    repaint_and_compare(s, shadowed, px_rect(40, 40, 20, 14), px_rgba(255, 255, 255, 255), false);
    repaint_and_compare(s, painted, px_rect(150, 112, 30, 30), px_rgba(10, 200, 90, 255), false); /* passa da borda */

    /* ajuste não local: equalizar depende da imagem inteira */
    px_effect_init(&fx, PX_FX_EQUALIZE);
    ai = px_doc_add_layer(s->doc, "Equalizar");
    s->doc->layers[ai].kind = PX_LAYER_ADJUSTMENT;
    s->doc->layers[ai].adjustment = malloc(sizeof *s->doc->layers[ai].adjustment);
    *s->doc->layers[ai].adjustment = fx;
    CHECK(px_composite_halo(s->doc) < 0);
    repaint_and_compare(s, painted, px_rect(30, 30, 5, 5), px_rgba(0, 0, 255, 255), true);
    session_free(s);
}

/* Documento com estrutura maior que um bloco de composição (512 px): a composição
 * em blocos tem de bater com px_composite em regiões que cruzam as emendas. */
static void test_large_structured_tiles(void) {
    const int w = 1100, h = 700;
    PxDocument *d = px_doc_new(w, h, px_rgba(20, 40, 60, 255));
    PxRaster *base = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(base, x, y);
            p[0] = (uint8_t)(x * 255 / w);
            p[1] = (uint8_t)(y * 255 / h);
            p[2] = (uint8_t)(((x / 17) ^ (y / 19)) & 255);
            p[3] = 255;
        }
    px_doc_add_layer_with_pixels(d, base, 0, 0, "Base");

    PxRaster *patch = px_raster_new(w, h);
    fill_rect(patch, px_rect(450, 430, 180, 160), px_rgba(220, 60, 40, 220));
    int pi = px_doc_add_layer_with_pixels(d, patch, 0, 0, "Mancha");
    d->layers[pi].blend = PX_BLEND_MULTIPLY;
    d->layers[pi].opacity = 0.8f;

    int masked = px_doc_add_layer_with_pixels(d, px_raster_new_filled(w, h, px_rgba(250, 200, 20, 200)), 0, 0,
                                              "Máscara");
    d->layers[masked].mask = px_mask_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            d->layers[masked].mask->data[(size_t)y * w + x] = (uint8_t)((x * 7 + y * 5) & 255);
    d->layers[masked].mask_enabled = true;

    PxRaster *clip = px_raster_new(w, h);
    fill_rect(clip, px_rect(480, 450, 220, 180), px_rgba(255, 255, 255, 210));
    int ci = px_doc_add_layer_with_pixels(d, clip, 0, 0, "Recorte");
    int group = px_doc_group_layer(d, ci);
    CHECK(group >= 0);

    PxEffect blur;
    px_effect_init(&blur, PX_FX_GAUSSIAN_BLUR);
    px_effect_set(&blur, "radius", 3.0f);
    int ai = px_doc_add_layer(d, "Desfoque");
    d->layers[ai].kind = PX_LAYER_ADJUSTMENT;
    d->layers[ai].adjustment = malloc(sizeof *d->layers[ai].adjustment);
    CHECK(d->layers[ai].adjustment != NULL);
    if (!d->layers[ai].adjustment) {
        px_doc_free(d);
        return;
    }
    *d->layers[ai].adjustment = blur;

    PxLayerStyle style;
    px_style_init(&style);
    style.fx[PX_STYLE_DROP_SHADOW].enabled = true;
    style.fx[PX_STYLE_DROP_SHADOW].size = 3;
    style.fx[PX_STYLE_DROP_SHADOW].distance = 4;
    style.fx[PX_STYLE_DROP_SHADOW].angle = 45;
    CHECK(px_doc_set_style(d, pi, &style)); /* estilo depois do grupo: halo soma os alcances */

    CHECK(px_doc_validate_structure(d));
    CHECK(px_doc_has_structure(d));
    CHECK(px_composite_halo(d) > 0);

    PxRaster *full = px_composite(d);
    CHECK(full != NULL);
    const PxRect regions[] = {
        px_rect(0, 0, w, h),        px_rect(480, 440, 80, 60),    px_rect(500, 0, 50, h),
        px_rect(0, 500, w, 50),     px_rect(430, 400, 300, 250),  px_rect(w - 1, h - 1, 1, 1),
        px_rect(512, 512, 1, 1),    px_rect(-10, 490, 40, 40),    px_rect(1030, 620, 100, 100),
    };
    if (full) {
        for (size_t i = 0; i < PX_ARRAY_LEN(regions); ++i) {
            PxRect r = regions[i];
            PxRect clipped = px_rect_intersect(r, px_doc_rect(d));
            if (px_rect_is_empty(clipped)) continue;
            size_t stride = (size_t)r.w * 4u;
            uint8_t *buf = malloc(stride * (size_t)r.h);
            CHECK(buf != NULL);
            if (!buf) continue;
            memset(buf, 0, stride * (size_t)r.h);
            px_composite_region(d, r, buf, stride);
            for (int row = 0; row < clipped.h; ++row)
                CHECK(memcmp(buf + (size_t)row * stride, at(full, clipped.x, clipped.y + row),
                             (size_t)clipped.w * 4u) == 0);
            free(buf);
        }
        px_raster_release(full);
    }
    px_doc_free(d);
}

/* Dimensão acima da textura comum (16384): 20000 x 64 cabe no modelo denso e compõe. */
static void test_wide_document(void) {
    const int w = PX_MAX_DIM, h = 64;
    PxDocument *d = px_doc_new(w, h, px_rgba(0, 0, 0, 0));
    CHECK(d != NULL && d->width == w && d->height == h);
    if (!d) return;
    PxRaster *layer = px_raster_new(64, h);
    fill_rect(layer, px_rect(0, 0, 64, h), px_rgba(200, 40, 30, 255));
    int li = px_doc_add_layer_with_pixels(d, layer, w - 64, 0, "Fim");
    CHECK(li >= 0);
    PxRaster *flat = px_composite(d);
    CHECK(flat != NULL && flat->width == w && flat->height == h);
    if (flat) {
        const uint8_t *edge = at(flat, w - 1, h / 2);
        CHECK(edge[0] == 200 && edge[1] == 40 && edge[2] == 30 && edge[3] == 255);
        CHECK(at(flat, 0, 0)[3] == 0);
        px_raster_release(flat);
    }
    px_doc_free(d);
}

int main(void) {
    run_test("máscara de recorte: alfa, opacidade, base oculta, ajuste e mesclar", test_clipping_mask);
    run_test("camadas de preenchimento: cor, degradê, tela, máscara e rasterizar", test_fill_layers);
    run_test("projeto .opx v4: recorte, preenchimento, guias, canais e truncamento", test_project_v4);
    run_test("quatro cantos: inclinar, perspectiva, inválidos, máscara e seleção", test_quad_warp);
    run_test("pintura em máscara e máscara rápida", test_mask_painting);
    run_test("guias e encaixe em guias e grade", test_guides_and_snap);
    run_test("canais alfa: salvar, carregar, combinar, cortar e excluir", test_channels);
    run_test("cache de limites da seleção: forma, canais, máscara e undo/redo", test_selection_bounds_cache);
    run_test("cache de limites da seleção: girar, espelhar, redimensionar, transformar e cortar", test_selection_bounds_geometry);
    run_test("cache de limites: pintura na máscara rápida e na máscara de camada", test_selection_mask_paint_bounds);
    run_test("oráculo de composição: camadas, máscara e grupo igualam a composição completa", test_regions_match_full_plain_and_groups);
    run_test("oráculo de composição: ajustes pontual, global e espacial por região", test_regions_match_full_adjustments);
    run_test("área suja com estrutura: halo da composição, não o documento inteiro", test_dirty_area_with_structure);
    run_test("composição em blocos: documento grande com estrutura cruza emendas", test_large_structured_tiles);
    run_test("documento largo: 20000 px por lado compõe e responde", test_wide_document);
    printf("\nComposição: %d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
