/*
 * Leva 3b (especificacao/19): pincel do histórico, borrachas de fundo e mágica,
 * substituição de cor, simetria, ponta amostrada, carimbo de padrão, olhos
 * vermelhos, laço magnético, seleção rápida, os arquivos das bibliotecas,
 * degradê com várias paradas, preenchimento com padrão e o .apx versão 5.
 */
#include "test.h"
#include "core/px_composite.h"
#include "core/px_livewire.h"
#include "core/px_redeye.h"
#include "core/px_select.h"
#include "core/px_transform.h"
#include "editor/commands.h"
#include "editor/edit_compose.h"
#include "editor/edit_fill.h"
#include "editor/edit_ops.h"
#include "io/px_apx.h"
#include "io/px_file.h"
#include "io/px_library.h"
#include "io/px_swatch.h"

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

/* Prepara pixels fora do histórico. O raster pode estar compartilhado com um estado
 * guardado: a cópia na escrita vale também para o teste, senão o estado mudaria junto
 * (o build de depuração aborta no desfazer, ver px_history.h). */
static void fill(PxDocument *d, int x0, int y0, int w, int h, PxColor8 c) {
    px_raster_make_unique(&d->layers[d->active].pixels);
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) {
            uint8_t *p = at(d, x, y);
            p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = c.a;
        }
}

/* Preparo dentro de uma sessão: o estado atual do histórico é regravado com ele, como
 * se o documento tivesse sido aberto assim; desfazer depois volta ao preparo. */
static void prepare(Session *s, int x0, int y0, int w, int h, PxColor8 c) {
    fill(s->doc, x0, y0, w, h, c);
    PxHistoryEntry *e = &s->history.entries[s->history.current];
    px_doc_free(e->state);
    e->state = px_doc_snapshot(s->doc);
    e->fingerprint = PX_HISTORY_CHECKS ? px_doc_fingerprint(e->state) : 0;
}

static PxColor8 gray(uint8_t v) { return px_rgba(v, v, v, 255); }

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

/* ---------------------------------------------------------------------------
 * Núcleo: modos novos do traço
 * ------------------------------------------------------------------------- */

static void test_history_mode(void) {
    PxDocument *d = px_doc_new(30, 30, gray(200));
    fill(d, 0, 0, 30, 30, px_rgba(10, 20, 30, 255));
    PxRaster *source = px_layer_to_canvas(d, d->active); /* o "estado de origem" */
    fill(d, 0, 0, 30, 30, CLEAR);                        /* depois disso a camada foi apagada */
    PxBrush b = brush(10, 1);
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_HISTORY, gray(0)));
    px_stroke_set_source(&s, source, 0, 0);
    px_stroke_to(&s, d, 15, 15);
    px_stroke_to(&s, d, 20, 15);
    CHECK(s.changed);
    px_stroke_end(&s);
    const uint8_t *p = at(d, 17, 15);
    CHECK(p[0] == 10 && p[1] == 20 && p[2] == 30 && p[3] == 255); /* volta à origem, inclusive o alfa */
    CHECK(at(d, 2, 2)[3] == 0);                                     /* fora da ponta, nada muda */
    px_raster_release(source);
    px_doc_free(d);
}

static void test_background_eraser(void) {
    PxDocument *d = px_doc_new(40, 20, gray(255));
    fill(d, 20, 0, 20, 20, gray(0)); /* metade direita preta */
    PxBrush b = brush(16, 1);
    PxPaintOptions o = {.tolerance = 20, .contiguous = false};
    PxStroke s;
    CHECK(px_stroke_begin_ex(&s, d, &b, PX_PAINT_BG_ERASE, gray(0), &o));
    px_stroke_to(&s, d, 16, 10); /* centro no branco; a ponta cobre os dois lados */
    px_stroke_end(&s);
    CHECK(at(d, 14, 10)[3] == 0);   /* branco apagado */
    CHECK(at(d, 22, 10)[3] == 255); /* preto preservado */

    /* "proteger a cor da frente": com a frente branca, nada é apagado */
    PxDocument *e = px_doc_new(40, 20, gray(255));
    o.protect_fg = true;
    CHECK(px_stroke_begin_ex(&s, e, &b, PX_PAINT_BG_ERASE, gray(255), &o));
    px_stroke_to(&s, e, 16, 10);
    CHECK(!s.changed);
    px_stroke_end(&s);
    CHECK(at(e, 14, 10)[3] == 255);

    /* contígua: uma ilha branca dentro do preto, separada do centro, fica */
    PxDocument *f = px_doc_new(40, 20, gray(255));
    fill(f, 14, 0, 4, 20, gray(0)); /* faixa preta separa x < 14 de x ≥ 18 */
    o = (PxPaintOptions){.tolerance = 20, .contiguous = true};
    CHECK(px_stroke_begin_ex(&s, f, &b, PX_PAINT_BG_ERASE, gray(0), &o));
    px_stroke_to(&s, f, 12, 10);
    px_stroke_end(&s);
    CHECK(at(f, 11, 10)[3] == 0);
    CHECK(at(f, 19, 10)[3] == 255);
    px_doc_free(d);
    px_doc_free(e);
    px_doc_free(f);
}

static void test_color_replace(void) {
    PxDocument *d = px_doc_new(30, 20, px_rgba(200, 40, 40, 255));
    fill(d, 15, 0, 15, 20, gray(20)); /* metade direita quase preta */
    PxBrush b = brush(20, 1);
    PxPaintOptions o = {.tolerance = 40, .contiguous = false};
    PxStroke s;
    CHECK(px_stroke_begin_ex(&s, d, &b, PX_PAINT_COLOR_REPLACE, px_rgba(0, 0, 255, 255), &o));
    px_stroke_to(&s, d, 10, 10);
    px_stroke_end(&s);
    const uint8_t *p = at(d, 10, 10);
    CHECK(p[2] > p[0] && p[3] == 255); /* o vermelho virou azul */
    const uint8_t *q = at(d, 17, 10);
    CHECK(q[0] == 20 && q[1] == 20 && q[2] == 20); /* cor diferente da amostra: fica */
    px_doc_free(d);
}

static void test_symmetry(void) {
    PxDocument *d = px_doc_new(40, 40, CLEAR);
    PxBrush b = brush(4, 1);
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, gray(0)));
    px_stroke_set_symmetry(&s, PX_SYMMETRY_VERTICAL | PX_SYMMETRY_HORIZONTAL, 20, 20);
    px_stroke_to(&s, d, 8, 6);
    px_stroke_end(&s);
    CHECK(at(d, 8, 6)[3] == 255);
    CHECK(at(d, 31, 6)[3] == 255);  /* espelho vertical: x → 40 − x */
    CHECK(at(d, 8, 33)[3] == 255);  /* espelho horizontal */
    CHECK(at(d, 31, 33)[3] == 255); /* os dois */
    CHECK(at(d, 20, 20)[3] == 0);
    /* eixo não finito desliga a simetria */
    px_stroke_set_symmetry(&s, PX_SYMMETRY_VERTICAL, NAN, 0);
    CHECK(s.symmetry == 0);
    px_doc_free(d);
}

static void test_sampled_tip(void) {
    /* barra vertical preta de 2 × 10 em fundo branco */
    PxRaster *r = px_raster_new_filled(20, 20, gray(255));
    for (int y = 5; y < 15; ++y)
        for (int x = 9; x < 11; ++x) memcpy(px_raster_at(r, x, y), (uint8_t[]){0, 0, 0, 255}, 4);
    PxMask *tip = px_tip_from_raster(r, px_rect(0, 0, 20, 20), NULL, 512);
    CHECK(tip && tip->width == 2 && tip->height == 10);
    CHECK(px_tip_from_raster(r, px_rect(0, 0, 5, 5), NULL, 512) == NULL); /* só branco: sem tinta */
    PxMask *small = px_tip_from_raster(r, px_rect(0, 0, 20, 20), NULL, 5);
    CHECK(small && small->height == 5 && small->width == 1);
    px_mask_release(small);

    PxDocument *d = px_doc_new(40, 40, CLEAR);
    PxBrush b = brush(20, 1); /* lado maior da ponta = 20 px */
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_BRUSH, gray(0)));
    px_stroke_set_tip(&s, tip);
    px_stroke_to(&s, d, 20, 20);
    px_stroke_end(&s);
    CHECK(at(d, 20, 13)[3] > 200); /* ao longo da barra */
    CHECK(at(d, 26, 20)[3] == 0);  /* ao lado dela não */
    px_mask_release(tip);
    px_raster_release(r);
    px_doc_free(d);
}

static void test_pattern_mode(void) {
    PxRaster *pattern = px_raster_new(2, 1);
    memcpy(px_raster_at(pattern, 0, 0), (uint8_t[]){255, 0, 0, 255}, 4);
    memcpy(px_raster_at(pattern, 1, 0), (uint8_t[]){0, 0, 255, 255}, 4);
    PxDocument *d = px_doc_new(20, 20, CLEAR);
    PxBrush b = brush(12, 1);
    PxStroke s;
    CHECK(px_stroke_begin(&s, d, &b, PX_PAINT_PATTERN, gray(0)));
    px_stroke_set_source(&s, pattern, 0, 0);
    px_stroke_to(&s, d, 10, 10);
    px_stroke_end(&s);
    CHECK(at(d, 10, 10)[0] == 255 && at(d, 10, 10)[2] == 0); /* x par: vermelho */
    CHECK(at(d, 11, 10)[2] == 255 && at(d, 11, 10)[0] == 0); /* x ímpar: azul */
    px_raster_release(pattern);
    px_doc_free(d);
}

/* ---------------------------------------------------------------------------
 * Núcleo: borracha mágica, olhos vermelhos, bordas e seleção rápida
 * ------------------------------------------------------------------------- */

static void test_erase_mask(void) {
    PxDocument *d = px_doc_new(20, 20, gray(100));
    PxMask *m = px_mask_new(20, 20);
    px_mask_fill_rect(m, px_rect(0, 0, 10, 20));
    PxRect dirty;
    CHECK(px_erase_mask(d, m, 1.0f, &dirty));
    CHECK(at(d, 5, 5)[3] == 0 && at(d, 15, 5)[3] == 255);
    CHECK(!px_erase_mask(d, m, 1.0f, &dirty)); /* já transparente: nada muda */
    PxMask *half = px_mask_new(20, 20);
    px_mask_fill_rect(half, px_rect(10, 0, 10, 20));
    CHECK(px_erase_mask(d, half, 0.5f, &dirty));
    CHECK(at(d, 15, 5)[3] >= 126 && at(d, 15, 5)[3] <= 129);
    /* tamanho errado é recusado */
    PxMask *wrong = px_mask_new_full(5, 5);
    CHECK(!px_erase_mask(d, wrong, 1.0f, &dirty));
    px_mask_release(m);
    px_mask_release(half);
    px_mask_release(wrong);
    px_doc_free(d);
}

static void test_red_eye(void) {
    PxDocument *d = px_doc_new(40, 40, gray(120));
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x)
            if ((x - 20) * (x - 20) + (y - 20) * (y - 20) <= 25) memcpy(at(d, x, y), (uint8_t[]){220, 30, 40, 255}, 4);
    PxRect dirty;
    CHECK(px_red_eye(d, px_rect(10, 10, 20, 20), 0.5f, 0.5f, &dirty));
    const uint8_t *p = at(d, 20, 20);
    CHECK(p[0] <= p[1] + 10); /* o vermelho sumiu */
    CHECK(p[0] < 60);         /* e escureceu */
    CHECK(at(d, 12, 12)[0] == 120); /* o cinza em volta não muda */
    CHECK(!px_red_eye(d, px_rect(10, 10, 20, 20), 0.5f, 0.5f, &dirty)); /* nada mais de vermelho */
    CHECK(!px_red_eye(d, px_rect(100, 100, 5, 5), 0.5f, 0.5f, &dirty)); /* fora da tela */
    CHECK(px_redness((uint8_t[]){255, 0, 0, 255}) > 0.99f && px_redness((uint8_t[]){0, 255, 0, 255}) == 0.0f);
    px_doc_free(d);
}

/* Imagem com borda vertical em x = 20: preto à esquerda, branco à direita. */
static PxRaster *edge_image(int w, int h) {
    PxRaster *r = px_raster_new_filled(w, h, gray(255));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w / 2; ++x) memcpy(px_raster_at(r, x, y), (uint8_t[]){0, 0, 0, 255}, 4);
    return r;
}

static void test_livewire(void) {
    PxRaster *r = edge_image(40, 40);
    PxLiveWire w;
    CHECK(px_livewire_init(&w, r));
    int sx, sy;
    px_livewire_snap(&w, 14.0f, 10.0f, 8, 0.1f, &sx, &sy);
    CHECK(sx >= 19 && sx <= 20 && sy >= 2 && sy <= 18); /* puxado para a borda */
    px_livewire_snap(&w, 5.0f, 10.0f, 3, 0.1f, &sx, &sy);
    CHECK(sx == 5 && sy == 10); /* sem borda por perto: fica onde está */
    float *pts = NULL;
    int n = px_livewire_path(&w, 19, 2, 19, 37, 10, 0.1f, &pts);
    CHECK(n >= 36);
    bool along = true;
    for (int i = 0; i < n; ++i)
        if (pts[i * 2] < 18.0f || pts[i * 2] > 21.0f) along = false;
    CHECK(along); /* o caminho segue a borda */
    CHECK(pts[0] == 19.5f && pts[1] == 2.5f && pts[(n - 1) * 2 + 1] == 37.5f);
    free(pts);
    CHECK(px_livewire_path(&w, 0, 0, 0, 0, 4, 0.1f, &pts) == 1);
    free(pts);
    px_livewire_free(&w);
    PxLiveWire empty;
    CHECK(!px_livewire_init(&empty, NULL));
    px_raster_release(r);
}

static void test_quick_select(void) {
    PxRaster *r = edge_image(60, 40);
    PxMask *seeds = px_mask_new(60, 40);
    px_mask_fill_rect(seeds, px_rect(5, 15, 4, 4));
    check_mask_cache(seeds);
    PxMask *m = px_select_grow_seeds(r, seeds, 200.0f);
    CHECK(m != NULL);
    check_mask_cache(m);
    CHECK(px_mask_get(m, 2, 2) == 255 && px_mask_get(m, 28, 38) == 255); /* toda a metade preta */
    CHECK(px_mask_get(m, 31, 20) == 0 && px_mask_get(m, 55, 5) == 0);   /* a branca não */
    px_mask_release(m);
    /* o alcance limita o crescimento */
    m = px_select_grow_seeds(r, seeds, 4.0f);
    check_mask_cache(m);
    CHECK(px_mask_get(m, 6, 16) == 255 && px_mask_get(m, 25, 16) == 0);
    px_mask_release(m);
    PxMask *none = px_mask_new(60, 40);
    check_mask_cache(none);
    CHECK(px_select_grow_seeds(r, none, 10.0f) == NULL);
    PxMask *wrong = px_mask_new_full(5, 5);
    CHECK(px_select_grow_seeds(r, wrong, 10.0f) == NULL);
    px_mask_release(none);
    px_mask_release(wrong);
    px_mask_release(seeds);
    px_raster_release(r);
}

/* Cache de limites do PxMask: toda operação que mexe na máscara o invalida/atualiza. */
static void test_mask_cache_regression(void) {
    PxRect b = {0};
    PxMask *m = px_mask_new(24, 16);
    CHECK(px_mask_is_empty(m)); /* primeira consulta: ainda sem cache */
    check_mask_cache(m);
    px_mask_fill_rect(m, px_rect(5, 4, 6, 5));
    check_mask_cache(m);
    px_mask_fill_ellipse(m, px_rect(14, 2, 7, 9));
    check_mask_cache(m);
    px_mask_fill_polygon(m, (const float[]){1, 1, 10, 1, 6, 12}, 3);
    check_mask_cache(m);
    px_mask_fill_line(m, 2, 14, 22, 14, 3.0f);
    check_mask_cache(m);
    px_mask_fill_rect(m, px_rect(100, 100, 5, 5)); /* recorte vazio: nada muda */
    check_mask_cache(m);

    PxMask *other = px_mask_new(24, 16);
    px_mask_fill_rect(other, px_rect(10, 6, 8, 8));
    check_mask_cache(other);
    px_mask_combine(m, other, PX_SEL_ADD);
    check_mask_cache(m);
    px_mask_combine(m, other, PX_SEL_SUBTRACT);
    check_mask_cache(m);
    px_mask_combine(m, other, PX_SEL_INTERSECT);
    check_mask_cache(m);
    px_mask_combine(m, other, PX_SEL_REPLACE);
    check_mask_cache(m);
    px_mask_release(other);

    px_mask_invert(m);
    check_mask_cache(m);
    px_mask_feather(m, 1.5f);
    check_mask_cache(m);
    px_mask_grow(m, 2.0f);
    check_mask_cache(m);
    px_mask_grow(m, -2.0f);
    check_mask_cache(m);
    PxMask *tmp = px_mask_border(m, 3.0f);
    check_mask_cache(tmp);
    px_mask_release(tmp);
    px_mask_smooth(m, 1.0f);
    check_mask_cache(m);
    for (int pos = PX_STROKE_INSIDE; pos <= PX_STROKE_OUTSIDE; ++pos) {
        tmp = px_mask_stroke(m, 2.0f, (PxStrokePosition)pos);
        check_mask_cache(tmp);
        px_mask_release(tmp);
    }
    tmp = px_mask_clone(m);
    check_mask_cache(tmp);
    px_mask_release(tmp);
    tmp = px_mask_crop(m, px_rect(2, 3, 15, 10));
    check_mask_cache(tmp);
    px_mask_release(tmp);
    tmp = px_mask_crop_fill(m, px_rect(-2, -1, 20, 12), 77);
    check_mask_cache(tmp);
    px_mask_release(tmp);
    tmp = px_mask_resampled(m, 12, 8);
    check_mask_cache(tmp);
    px_mask_release(tmp);
    tmp = px_mask_flipped(m, true);
    check_mask_cache(tmp);
    px_mask_release(tmp);
    tmp = px_mask_rotated(m, 1);
    check_mask_cache(tmp);
    px_mask_release(tmp);
    tmp = NULL;
    CHECK(px_mask_transform(m, &(PxTransform){1.2, 1.2, 15.0}, 0, &tmp) == PX_TRANSFORM_OK);
    check_mask_cache(tmp);
    px_mask_release(tmp);
    PxMask *warped = NULL;
    PxRect wb = {0};
    const PxQuad quad = {.x = {2, 21, 21, 2}, .y = {2, 2, 21, 21}};
    CHECK(px_mask_warp(m, &quad, 0, &warped, &wb) == PX_TRANSFORM_OK);
    check_mask_cache(warped);
    px_mask_release(warped);

    /* Parcialmente transparente: bytes 1..127 contam nos limites, mas não no contorno. */
    PxMask *soft = px_mask_new(10, 8);
    soft->data[2 * 10 + 3] = 40;
    soft->data[5 * 10 + 8] = 90;
    px_mask_invalidate(soft);
    check_mask_cache(soft);
    CHECK(px_mask_bounds(soft, &b) && b.x == 3 && b.y == 2 && b.w == 6 && b.h == 4);
    float *seg = NULL;
    CHECK(px_mask_outline(soft, &seg) == 0);
    free(seg);
    px_mask_release(soft);

    PxMask *filled = px_mask_new_filled(5, 4, 255);
    check_mask_cache(filled);
    px_mask_invert(filled);
    check_mask_cache(filled);
    CHECK(px_mask_is_empty(filled));
    px_mask_release(filled);

    /* Escrita direta em data com o cache quente: invalidar reflete o novo pixel. */
    PxMask *direct = px_mask_new(8, 6);
    px_mask_fill_rect(direct, px_rect(2, 2, 2, 2));
    check_mask_cache(direct);
    direct->data[(size_t)5 * 8 + 7] = 200;
    px_mask_invalidate(direct);
    check_mask_cache(direct);
    CHECK(px_mask_bounds(direct, &b) && b.x == 2 && b.y == 2 && b.w == 6 && b.h == 4);
    px_mask_release(direct);
    px_mask_release(m);
}

/* ---------------------------------------------------------------------------
 * Arquivos das bibliotecas
 * ------------------------------------------------------------------------- */

static void test_library_files(void) {
    PxMask *tip = px_mask_new(3, 2);
    tip->data[0] = 255;
    tip->data[4] = 128;
    char err[256];
    CHECK(px_tip_save(tip, "tip_test.png", err, sizeof err));
    PxMask *back = px_tip_load("tip_test.png", err, sizeof err);
    CHECK(back && back->width == 3 && back->height == 2 && back->data[0] == 255 && back->data[4] == 128 &&
          back->data[1] == 0);
    px_mask_release(back);
    px_mask_release(tip);

    PxRaster *p = px_raster_new(2, 2);
    memcpy(px_raster_at(p, 1, 1), (uint8_t[]){1, 2, 3, 4}, 4);
    CHECK(px_pattern_save(p, "pattern_test.png", err, sizeof err));
    PxRaster *q = px_pattern_load("pattern_test.png", err, sizeof err);
    CHECK(q && q->width == 2 && memcmp(px_raster_at(q, 1, 1), (uint8_t[]){1, 2, 3, 4}, 4) == 0);
    px_raster_release(q);
    px_raster_release(p);
    CHECK(px_tip_load("nao_existe.png", err, sizeof err) == NULL && err[0]);
    px_write_file("bad_test.png", "xx", 2);
    CHECK(px_pattern_load("bad_test.png", err, sizeof err) == NULL);
    px_remove_file("tip_test.png");
    px_remove_file("pattern_test.png");
    px_remove_file("bad_test.png");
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

static void click(Editor *ed, float x, float y, int mods) {
    editor_pointer_press(ed, x, y, ED_BUTTON_PRIMARY, mods);
    editor_pointer_release(ed, x, y, ED_BUTTON_PRIMARY, mods);
}

static void test_editor_keys(void) {
    Editor ed;
    setup(&ed, 10, 10, gray(255));
    CHECK(editor_key(&ed, 'Y', 0) && ed.tool == TOOL_HISTORY_BRUSH);
    CHECK(editor_key(&ed, 'E', 0) && ed.tool == TOOL_ERASER);
    CHECK(editor_key(&ed, 'E', 0) && ed.tool == TOOL_BG_ERASER);
    CHECK(editor_key(&ed, 'E', 0) && ed.tool == TOOL_MAGIC_ERASER);
    CHECK(editor_key(&ed, 'L', 0) && ed.tool == TOOL_LASSO);
    CHECK(editor_key(&ed, 'L', 0) && ed.tool == TOOL_POLYGON_LASSO);
    CHECK(editor_key(&ed, 'L', 0) && ed.tool == TOOL_MAGNETIC_LASSO);
    CHECK(editor_key(&ed, 'W', 0) && ed.tool == TOOL_MAGIC_WAND);
    CHECK(editor_key(&ed, 'W', 0) && ed.tool == TOOL_QUICK_SELECT);
    CHECK(editor_brush(&ed, TOOL_HISTORY_BRUSH) == &ed.ts.history);
    CHECK(editor_brush(&ed, TOOL_MAGIC_ERASER) == NULL);
    editor_free(&ed);
}

static void test_editor_history_brush(void) {
    Editor ed;
    Session *ses = setup(&ed, 40, 20, gray(255));
    editor_set_tool(&ed, TOOL_BRUSH);
    ed.ts.fg = px_rgba(255, 0, 0, 255);
    drag_line(&ed, 5, 10, 35, 10, 0);
    CHECK(at(ses->doc, 20, 10)[1] == 0);
    editor_set_tool(&ed, TOOL_HISTORY_BRUSH);
    ed.ts.history.size = 6;
    CHECK(session_history_source(ses) == 0);
    int count = ses->history.count;
    drag_line(&ed, 15, 10, 25, 10, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(at(ses->doc, 20, 10)[1] == 255); /* voltou ao branco do estado inicial */
    CHECK(at(ses->doc, 8, 10)[1] == 0);    /* fora do traço continua vermelho */

    /* origem = estado atual: nada muda e nenhum estado novo */
    CHECK(editor_set_history_source(&ed, ses->history.current));
    count = ses->history.count;
    drag_line(&ed, 15, 10, 25, 10, 0);
    CHECK(ses->history.count == count);
    CHECK(!editor_set_history_source(&ed, 99) && !editor_set_history_source(&ed, -1));

    /* camada criada depois do estado de origem: recusa */
    CHECK(editor_set_history_source(&ed, 0));
    CHECK(command_run(&ed, CMD_LAYER_NEW));
    count = ses->history.count;
    drag_line(&ed, 15, 10, 25, 10, 0);
    CHECK(ses->history.count == count);
    CHECK(strstr(ed.status, "camada") != NULL);
    editor_free(&ed);
}

static void test_editor_erasers(void) {
    Editor ed;
    Session *ses = setup(&ed, 40, 20, gray(255));
    prepare(ses, 20, 0, 20, 20, gray(0));
    editor_set_tool(&ed, TOOL_MAGIC_ERASER);
    int count = ses->history.count;
    click(&ed, 5, 5, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(at(ses->doc, 10, 10)[3] == 0 && at(ses->doc, 30, 10)[3] == 255);
    click(&ed, 5, 5, 0); /* já transparente: nenhum estado novo */
    CHECK(ses->history.count == count + 1);
    CHECK(command_run(&ed, CMD_UNDO));
    CHECK(at(ses->doc, 10, 10)[3] == 255);

    editor_set_tool(&ed, TOOL_BG_ERASER);
    ed.ts.bg_tolerance = 20;
    ed.ts.bg_eraser.size = 20;
    int current = ses->history.current; /* depois do desfazer, o estado novo substitui o refazer */
    drag_line(&ed, 12, 10, 16, 10, 0);
    CHECK(ses->history.current == current + 1);
    CHECK(at(ses->doc, 14, 10)[3] == 0 && at(ses->doc, 22, 10)[3] == 255);

    /* bloqueio: recusa sem estado */
    ses->doc->layers[ses->doc->active].locked = true;
    count = ses->history.count;
    click(&ed, 30, 10, 0);
    CHECK(ses->history.count == count);
    editor_free(&ed);
}

static void test_editor_symmetry_and_tips(void) {
    Editor ed;
    Session *ses = setup(&ed, 40, 40, gray(255));
    editor_set_tool(&ed, TOOL_BRUSH);
    ed.ts.symmetry = PX_SYMMETRY_VERTICAL;
    ed.ts.brush.size = 4;
    ed.ts.brush.hardness = 1;
    drag_line(&ed, 6, 10, 8, 10, 0);
    CHECK(at(ses->doc, 7, 10)[0] == 0 && at(ses->doc, 33, 10)[0] == 0);
    OverlayList overlays = {0};
    ed.hovering = true;
    editor_overlays(&ed, &overlays);
    CHECK(overlays.count >= 3); /* eixo + cursor + cursor espelhado */
    ed.ts.symmetry = 0;

    /* ponta definida pela seleção: vira a ponta da ferramenta ativa */
    prepare(ses, 0, 30, 40, 10, gray(255));
    prepare(ses, 10, 32, 2, 6, gray(0));
    PxMask *sel = px_mask_new(40, 40);
    px_mask_fill_rect(sel, px_rect(0, 30, 40, 10));
    px_doc_apply_selection(ses->doc, sel, PX_SEL_REPLACE);
    CHECK(editor_define_tip(&ed) == 1 && ed.ts.brush.tip == 1 && ed.tip_count == 1);
    CHECK(editor_tip_for(&ed, &ed.ts.brush) == ed.tips[0] && ed.tips[0]->width == 2 && ed.tips[0]->height == 6);
    px_doc_deselect(ses->doc);
    ed.ts.pencil.tip = 1;
    CHECK(editor_tip_remove(&ed, 1) && ed.tip_count == 0 && ed.ts.brush.tip == 0 && ed.ts.pencil.tip == 0);
    CHECK(!editor_tip_remove(&ed, 1));
    /* área sem tinta: recusa */
    PxMask *white = px_mask_new(40, 40);
    px_mask_fill_rect(white, px_rect(20, 30, 5, 5));
    px_doc_apply_selection(ses->doc, white, PX_SEL_REPLACE);
    CHECK(editor_define_tip(&ed) == 0 && ed.tip_count == 0);
    editor_free(&ed);
}

static void test_editor_pattern_stamp(void) {
    Editor ed;
    Session *ses = setup(&ed, 40, 20, gray(255));
    editor_set_tool(&ed, TOOL_PATTERN_STAMP);
    int count = ses->history.count;
    drag_line(&ed, 10, 10, 20, 10, 0); /* sem padrão: recusa */
    CHECK(ses->history.count == count && strstr(ed.status, "padrão") != NULL);

    prepare(ses, 0, 0, 1, 1, px_rgba(255, 0, 0, 255));
    prepare(ses, 1, 0, 1, 1, px_rgba(0, 0, 255, 255));
    PxMask *sel = px_mask_new(40, 20);
    px_mask_fill_rect(sel, px_rect(0, 0, 2, 1));
    px_doc_apply_selection(ses->doc, sel, PX_SEL_REPLACE);
    CHECK(editor_define_pattern(&ed, NULL) == 0 && ed.pattern_count == 1);
    CHECK(strcmp(ed.pattern_names[0], "Padrão 1") == 0);
    px_doc_deselect(ses->doc);
    drag_line(&ed, 10, 10, 20, 10, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(at(ses->doc, 14, 10)[0] == 255 && at(ses->doc, 15, 10)[2] == 255); /* alinhado ao documento */
    CHECK(editor_pattern_remove(&ed, 0) && ed.pattern_count == 0 && editor_pattern(&ed) == NULL);
    editor_free(&ed);
}

static void test_editor_red_eye(void) {
    Editor ed;
    Session *ses = setup(&ed, 60, 60, gray(120));
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 60; ++x)
            if ((x - 30) * (x - 30) + (y - 30) * (y - 30) <= 16) memcpy(at(ses->doc, x, y), (uint8_t[]){230, 20, 30, 255}, 4);
    editor_set_tool(&ed, TOOL_RED_EYE);
    int count = ses->history.count;
    click(&ed, 31, 30, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(at(ses->doc, 30, 30)[0] < 80);
    click(&ed, 31, 30, 0); /* nada mais de vermelho: aviso, sem estado */
    CHECK(ses->history.count == count + 1 && strstr(ed.status, "vermelho") != NULL);
    editor_free(&ed);
}

static void test_editor_quick_select(void) {
    Editor ed;
    Session *ses = setup(&ed, 60, 40, gray(255));
    prepare(ses, 0, 0, 30, 40, gray(0));
    editor_set_tool(&ed, TOOL_QUICK_SELECT);
    ed.ts.quick_select.size = 6;
    int count = ses->history.count;
    uint32_t preview = ses->selection_preview;
    drag_line(&ed, 8, 10, 12, 20, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(ses->selection_preview != preview);
    PxDocument *d = ses->doc;
    CHECK(d->selection && px_mask_get(d->selection, 10, 15) == 255 && px_mask_get(d->selection, 45, 15) == 0);
    check_selection_cache(ses->doc);
    PxRect b = {0};
    CHECK(px_doc_selection_bounds(ses->doc, &b) && b.x >= 0 && b.x + b.w <= 30); /* só a metade preta */
    /* com seleção, o gesto sem modificador acrescenta */
    drag_line(&ed, 45, 10, 46, 12, 0);
    CHECK(px_mask_get(d->selection, 10, 15) == 255 && px_mask_get(d->selection, 50, 30) == 255);
    check_selection_cache(ses->doc);
    /* Alt subtrai */
    drag_line(&ed, 45, 10, 46, 12, ED_MOD_ALT);
    CHECK(px_mask_get(d->selection, 50, 30) == 0 && px_mask_get(d->selection, 10, 15) == 255);
    check_selection_cache(ses->doc);
    /* gesto interrompido: a seleção volta a ser a de antes */
    count = ses->history.count;
    editor_pointer_press(&ed, 45, 10, ED_BUTTON_PRIMARY, 0);
    check_selection_cache(ses->doc); /* prévia do gesto em andamento */
    editor_cancel_gesture(&ed);
    CHECK(ses->history.count == count && px_mask_get(d->selection, 50, 30) == 0);
    check_selection_cache(ses->doc);
    /* desfazer/refazer trocam a máscara ativa; os limites têm de acompanhar */
    edit_undo(&ed);
    check_selection_cache(ses->doc);
    edit_redo(&ed);
    check_selection_cache(ses->doc);
    editor_free(&ed);
}

static void test_editor_magnetic_lasso(void) {
    Editor ed;
    Session *ses = setup(&ed, 60, 60, gray(255));
    prepare(ses, 15, 15, 30, 30, gray(0)); /* quadrado preto */
    editor_set_tool(&ed, TOOL_MAGNETIC_LASSO);
    ed.ts.lasso_frequency = 100;
    int count = ses->history.count;
    click(&ed, 15, 15, 0);
    editor_pointer_move(&ed, 44, 15, 0, true);
    click(&ed, 44, 15, 0);
    editor_pointer_move(&ed, 44, 44, 0, true);
    click(&ed, 44, 44, 0);
    editor_pointer_move(&ed, 15, 44, 0, true);
    click(&ed, 15, 44, 0);
    OverlayList overlays = {0};
    editor_overlays(&ed, &overlays);
    CHECK(overlays.count >= 1);
    CHECK(editor_key(&ed, ED_KEY_ENTER, 0));
    CHECK(ses->history.count == count + 1);
    PxDocument *d = ses->doc;
    CHECK(d->selection && px_mask_get(d->selection, 30, 30) == 255 && px_mask_get(d->selection, 5, 5) == 0);
    /* Esc abandona sem estado */
    count = ses->history.count;
    click(&ed, 15, 15, 0);
    click(&ed, 40, 15, 0);
    CHECK(editor_key(&ed, ED_KEY_ESCAPE, 0));
    CHECK(!editor_key(&ed, ED_KEY_ENTER, 0) || ses->history.count == count);
    CHECK(ses->history.count == count);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Degradê com várias paradas e padrões (preenchimento e camadas)
 * ------------------------------------------------------------------------- */

static PxGradient three_stops(void) {
    PxGradient g;
    memset(&g, 0, sizeof g);
    g.count = 3;
    const float colors[3][4] = {{1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}};
    for (int i = 0; i < 3; ++i) {
        g.stops[i].position = (float)i * 0.5f;
        memcpy(g.stops[i].color, colors[i], sizeof colors[i]);
    }
    return g;
}

static void test_gradient_stops(void) {
    PxGradient g = three_stops();
    CHECK(px_gradient_valid(&g));
    PxGradient bad = g;
    bad.count = 1;
    CHECK(!px_gradient_valid(&bad));
    bad = g;
    bad.stops[1].position = 0.9f;
    bad.stops[2].position = 0.8f; /* fora de ordem */
    CHECK(!px_gradient_valid(&bad));
    bad = g;
    bad.stops[0].color[2] = 1.5f;
    CHECK(!px_gradient_valid(&bad));
    bad = g;
    bad.stops[0].position = NAN;
    CHECK(!px_gradient_valid(&bad));

    float c[4];
    px_gradient_sample(&g, 0.25f, c);
    CHECK_NEAR(c[0], 0.5, 1e-5);
    CHECK_NEAR(c[1], 0.5, 1e-5);
    CHECK_NEAR(c[2], 0.0, 1e-5);
    px_gradient_sample(&g, -3.0f, c);
    CHECK_NEAR(c[0], 1.0, 1e-6);
    px_gradient_sample(&g, 7.0f, c);
    CHECK_NEAR(c[2], 1.0, 1e-6);
    PxGradient r = g;
    px_gradient_reverse(&r);
    CHECK(px_gradient_valid(&r));
    px_gradient_sample(&r, 0.0f, c);
    CHECK_NEAR(c[2], 1.0, 1e-6);
    px_gradient_sample(&r, 0.75f, c);
    CHECK_NEAR(c[0], 0.5, 1e-5);
    CHECK_NEAR(c[1], 0.5, 1e-5);

    /* três cores ao longo da camada */
    PxDocument *d = px_doc_new(30, 2, gray(255));
    PxRect dirty;
    CHECK(px_draw_gradient_stops(d, 0, 0, 30, 0, PX_GRADIENT_LINEAR, &g, 1, &dirty));
    CHECK(at(d, 0, 0)[0] > 230 && at(d, 15, 0)[1] > 230 && at(d, 29, 1)[2] > 230);
    CHECK(!px_draw_gradient_stops(d, 0, 0, 30, 0, PX_GRADIENT_LINEAR, &bad, 1, &dirty));
    px_doc_free(d);

    /* duas paradas equivalem ao degradê de duas cores */
    PxDocument *a = px_doc_new(17, 9, gray(40)), *b = px_doc_new(17, 9, gray(40));
    const PxColor8 c0 = px_rgba(200, 30, 90, 255), c1 = px_rgba(10, 220, 60, 128);
    PxGradient two;
    const float f0[4] = {200 / 255.0f, 30 / 255.0f, 90 / 255.0f, 1}, f1[4] = {10 / 255.0f, 220 / 255.0f, 60 / 255.0f,
                                                                           128 / 255.0f};
    px_gradient_from_colors(&two, f0, f1);
    CHECK(px_draw_gradient(a, 2, 1, 14, 7, PX_GRADIENT_RADIAL, c0, c1, 0.8f, &dirty));
    CHECK(px_draw_gradient_stops(b, 2, 1, 14, 7, PX_GRADIENT_RADIAL, &two, 0.8f, &dirty));
    int worst = 0;
    for (int y = 0; y < 9; ++y)
        for (int x = 0; x < 17; ++x)
            for (int k = 0; k < 4; ++k) worst = px_maxi(worst, abs(at(a, x, y)[k] - at(b, x, y)[k]));
    CHECK(worst <= 1);
    px_doc_free(a);
    px_doc_free(b);
}

static PxRaster *two_pixel_pattern(void) {
    PxRaster *p = px_raster_new(2, 1);
    uint8_t *q = px_raster_at(p, 0, 0);
    q[0] = 255, q[3] = 255;
    q = px_raster_at(p, 1, 0);
    q[2] = 255, q[3] = 255;
    return p;
}

static void test_pattern_fill(void) {
    PxDocument *d = px_doc_new(7, 3, gray(255));
    PxRaster *pattern = two_pixel_pattern();
    PxFillOptions o = {.color = gray(0), .opacity = 1, .mode = PX_BLEND_NORMAL, .pattern = pattern};
    PxRect dirty;
    CHECK(px_fill_blend(d, NULL, &o, &dirty));
    CHECK(at(d, 0, 0)[0] == 255 && at(d, 1, 0)[2] == 255 && at(d, 2, 2)[0] == 255 && at(d, 5, 1)[2] == 255);
    CHECK(at(d, 4, 1)[1] == 0); /* nada da cor */
    /* meia opacidade, dentro da seleção */
    fill(d, 0, 0, 7, 3, gray(255));
    PxMask *sel = px_mask_new(7, 3);
    px_mask_fill_rect(sel, px_rect(2, 0, 2, 3));
    px_doc_apply_selection(d, sel, PX_SEL_REPLACE);
    o.opacity = 0.5f;
    CHECK(px_fill_blend(d, NULL, &o, &dirty));
    CHECK(at(d, 0, 0)[1] == 255 && abs(at(d, 2, 0)[1] - 128) <= 1 && at(d, 2, 0)[0] == 255);
    px_raster_release(pattern);
    px_doc_free(d);
}

static void test_pattern_fill_layer(void) {
    PxDocument *d = px_doc_new(6, 2, gray(255));
    PxRaster *pattern = two_pixel_pattern();
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_PATTERN, gray(0), gray(0));
    CHECK(!px_fill_spec_valid(&spec)); /* padrão sem pixels */
    spec.pattern = pattern;
    CHECK(px_fill_spec_valid(&spec));
    int index = px_doc_add_fill_layer(d, &spec, NULL);
    CHECK(index == 1 && d->layers[1].fill && d->layers[1].fill->pattern == pattern);
    CHECK(strcmp(d->layers[1].name, "Preenchimento de padrão") == 0);
    px_raster_release(pattern); /* a camada guarda a própria referência */
    PxRaster *image = px_composite(d);
    CHECK(px_raster_at(image, 0, 0)[0] == 255 && px_raster_at(image, 3, 1)[2] == 255 &&
          px_raster_at(image, 4, 0)[1] == 0);
    px_raster_release(image);

    /* escala 2: ladrilhos de 4 × 2 */
    PxFillSpec bigger;
    px_fill_spec_copy(&bigger, d->layers[1].fill);
    bigger.scale = 2.0f;
    CHECK(px_doc_set_fill(d, 1, &bigger));
    px_fill_spec_clear(&bigger);
    image = px_composite(d);
    CHECK(px_raster_at(image, 1, 0)[0] == 255 && px_raster_at(image, 2, 1)[2] == 255 &&
          px_raster_at(image, 4, 0)[0] == 255);
    px_raster_release(image);
    px_doc_free(d);
}

static void test_project_v5(void) {
    PxDocument *d = px_doc_new(8, 4, gray(255));
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_GRADIENT, gray(0), gray(255));
    spec.stops = three_stops();
    spec.stops.stops[1].position = 0.25f;
    spec.stops.stops[1].color[3] = 0.5f;
    int gradient = px_doc_add_fill_layer(d, &spec, "Três cores");
    PxRaster *pattern = two_pixel_pattern();
    px_fill_spec_default(&spec, PX_FILL_PATTERN, gray(0), gray(0));
    spec.pattern = pattern;
    spec.scale = 3.0f;
    int tiled = px_doc_add_fill_layer(d, &spec, "Ladrilhos");
    px_raster_release(pattern);
    CHECK(gradient == 1 && tiled == 2);

    uint8_t *data;
    size_t size;
    char err[256] = "";
    CHECK(px_apx_encode(d, &data, &size) && data[4] == 5);
    PxDocument *r = px_apx_decode(data, size, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        const PxFillSpec *g = r->layers[gradient].fill, *p = r->layers[tiled].fill;
        CHECK(g && g->stops.count == 3 && p && p->kind == PX_FILL_PATTERN && p->pattern);
        if (g && p && p->pattern) {
            CHECK_NEAR(g->stops.stops[1].position, 0.25, 1e-6);
            CHECK_NEAR(g->stops.stops[1].color[3], 0.5, 1e-6);
            CHECK_NEAR(p->scale, 3.0, 1e-6);
            CHECK(p->pattern->width == 2 && p->pattern->height == 1);
            CHECK(px_raster_at(p->pattern, 1, 0)[2] == 255 && px_raster_at(p->pattern, 0, 0)[0] == 255);
        }
        PxRaster *a = px_composite(d), *b = px_composite(r);
        CHECK(memcmp(px_raster_at(a, 0, 0), px_raster_at(b, 0, 0), (size_t)a->width * a->height * 4) == 0);
        px_raster_release(a);
        px_raster_release(b);
        px_doc_free(r);
    }
    for (size_t cut = 0; cut < size; cut += size / 29 + 1) {
        PxDocument *bad = px_apx_decode(data, cut, err, sizeof err);
        CHECK(bad == NULL);
        px_doc_free(bad);
    }
    free(data);
    px_doc_free(d);
}

static void test_editor_gradient_and_pattern_fill(void) {
    Editor ed;
    Session *ses = setup(&ed, 30, 4, gray(255));
    editor_set_tool(&ed, TOOL_GRADIENT);
    ed.ts.gradient_stops = three_stops();
    int count = ses->history.count;
    drag_line(&ed, 0, 2, 30, 2, 0);
    CHECK(ses->history.count == count + 1);
    CHECK(at(ses->doc, 0, 0)[0] > 230 && at(ses->doc, 15, 0)[1] > 230 && at(ses->doc, 29, 3)[2] > 230);
    ed.ts.gradient_reverse = true;
    drag_line(&ed, 0, 2, 30, 2, 0);
    CHECK(at(ses->doc, 0, 0)[2] > 230 && at(ses->doc, 29, 0)[0] > 230);

    /* Editar > Preencher com o padrão, desfazível */
    prepare(ses, 0, 0, 2, 1, CLEAR);
    prepare(ses, 0, 0, 1, 1, px_rgba(0, 200, 0, 255));
    prepare(ses, 1, 0, 1, 1, px_rgba(0, 0, 0, 0));
    PxMask *sel = px_mask_new(30, 4);
    px_mask_fill_rect(sel, px_rect(0, 0, 2, 1));
    px_doc_apply_selection(ses->doc, sel, PX_SEL_REPLACE);
    CHECK(editor_define_pattern(&ed, "Verde") == 0);
    px_doc_deselect(ses->doc);
    prepare(ses, 0, 0, 30, 4, gray(255));
    count = ses->history.count;
    PxFillOptions o = {.color = gray(0), .opacity = 1, .mode = PX_BLEND_NORMAL, .pattern = editor_pattern(&ed)};
    CHECK(edit_fill_options(&ed, &o));
    CHECK(ses->history.count == count + 1);
    CHECK(at(ses->doc, 2, 3)[0] == 0 && at(ses->doc, 2, 3)[1] == 200 && at(ses->doc, 3, 3)[0] == 255);
    CHECK(command_run(&ed, CMD_UNDO));
    CHECK(at(ses->doc, 2, 3)[0] == 255);

    /* camada de preenchimento de padrão pelo editor */
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_PATTERN, gray(0), gray(0));
    CHECK(!edit_fill_layer_add(&ed, &spec)); /* sem padrão: recusa sem estado */
    spec.pattern = ed.patterns[0];
    int current = ses->history.current; /* depois do desfazer, o estado novo substitui o refazer */
    CHECK(edit_fill_layer_add(&ed, &spec) && ses->history.current == current + 1);
    const PxLayer *l = &ses->doc->layers[ses->doc->active];
    CHECK(l->fill && l->fill->pattern == ed.patterns[0]);
    CHECK(editor_pattern_remove(&ed, 0) && ed.pattern_count == 0);
    CHECK(l->fill->pattern && l->fill->pattern->width == 2); /* a camada continua com a sua referência */
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Amostras de cor: .aco e .ase
 * ------------------------------------------------------------------------- */

static void be16(uint8_t **p, unsigned v) {
    (*p)[0] = (uint8_t)(v >> 8), (*p)[1] = (uint8_t)v;
    *p += 2;
}

static void be32(uint8_t **p, uint32_t v) {
    be16(p, v >> 16);
    be16(p, v & 0xFFFF);
}

static void bef(uint8_t **p, float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    be32(p, bits);
}

static bool near_rgb(const PxSwatch *s, int r, int g, int b, int tolerance) {
    return abs(s->rgb[0] - r) <= tolerance && abs(s->rgb[1] - g) <= tolerance && abs(s->rgb[2] - b) <= tolerance;
}

static void test_swatch_files(void) {
    PxSwatch in[3];
    memset(in, 0, sizeof in);
    memcpy(in[0].rgb, (uint8_t[]){217, 58, 64}, 3);
    strcpy(in[0].name, "Vermelho ação");
    memcpy(in[1].rgb, (uint8_t[]){0, 0, 0}, 3); /* sem nome */
    memcpy(in[2].rgb, (uint8_t[]){1, 254, 128}, 3);
    strcpy(in[2].name, "Verde \xF0\x9F\x8C\xBF"); /* fora do plano básico: par substituto no UTF-16 */
    for (int format = 0; format < PX_SWATCH_FORMAT_COUNT; ++format) {
        uint8_t *data;
        size_t size;
        CHECK(px_swatches_encode(in, 3, (PxSwatchFormat)format, &data, &size));
        CHECK(format != PX_SWATCH_ASE || memcmp(data, "ASEF", 4) == 0);
        int count = 0;
        char err[256] = "";
        PxSwatch *out = px_swatches_decode(data, size, &count, err, sizeof err);
        CHECK(out && count == 3);
        if (out && count == 3)
            for (int i = 0; i < 3; ++i) {
                CHECK(memcmp(out[i].rgb, in[i].rgb, 3) == 0);
                CHECK(strcmp(out[i].name, in[i].name) == 0);
            }
        free(out);
        for (size_t cut = 0; cut < size; cut += 3) { /* truncado: falha sem ler fora */
            int partial = 0;
            PxSwatch *bad = px_swatches_decode(data, cut, &partial, err, sizeof err);
            CHECK(bad == NULL || (format == PX_SWATCH_ACO && partial == 3)); /* .aco: a seção 1 sozinha vale */
            free(bad);
        }
        free(data);
    }
    /* gravar e ler do disco */
    const char *path = "amostras-teste.ase";
    char err[256] = "";
    CHECK(px_swatches_save(path, in, 3, PX_SWATCH_ASE, err, sizeof err));
    int count = 0;
    PxSwatch *loaded = px_swatches_load(path, &count, err, sizeof err);
    CHECK(loaded && count == 3 && strcmp(loaded[0].name, "Vermelho ação") == 0);
    free(loaded);
    px_remove_file(path);
    CHECK(px_swatches_load("nao-existe.aco", &count, err, sizeof err) == NULL && count == 0 && err[0]);

    /* .aco só com a seção 1: HSB, CMYK, Lab, cinza e um catálogo (pulado) */
    uint8_t aco[2 + 2 + 5 * 10], *p = aco;
    be16(&p, 1);
    be16(&p, 5);
    const unsigned colors[5][5] = {
        {1, 0, 65535, 65535, 0},         /* HSB: vermelho puro */
        {2, 0, 65535, 65535, 65535},     /* CMYK: ciano puro (0 = 100% de tinta) */
        {7, 10000, 0, 0, 0},             /* Lab: branco */
        {8, 10000, 0, 0, 0},             /* cinza: 100% de preto */
        {3, 1, 2, 3, 4},                 /* Pantone: sem conversão */
    };
    for (int i = 0; i < 5; ++i)
        for (int k = 0; k < 5; ++k) be16(&p, colors[i][k]);
    PxSwatch *list = px_swatches_decode(aco, sizeof aco, &count, err, sizeof err);
    CHECK(list && count == 4);
    if (list && count == 4) {
        CHECK(near_rgb(&list[0], 255, 0, 0, 0));
        CHECK(near_rgb(&list[1], 0, 255, 255, 0));
        CHECK(near_rgb(&list[2], 255, 255, 255, 1));
        CHECK(near_rgb(&list[3], 0, 0, 0, 0));
    }
    free(list);
    uint8_t version9[4] = {0, 9, 0, 0};
    CHECK(px_swatches_decode(version9, sizeof version9, &count, err, sizeof err) == NULL);

    /* .ase com grupo, CMYK, Lab, cinza e um modelo desconhecido */
    uint8_t ase[256];
    p = ase;
    memcpy(p, "ASEF", 4), p += 4;
    be16(&p, 1), be16(&p, 0), be32(&p, 6);
    be16(&p, 0xC001), be32(&p, 2 + 2 * 2), be16(&p, 2), be16(&p, 'G'), be16(&p, 0); /* grupo "G" */
    const struct { const char *model; int n; float v[4]; } entries[4] = {
        {"CMYK", 4, {0, 1, 1, 0}},   /* vermelho */
        {"LAB ", 3, {0.5f, 0, 0}},   /* cinza médio (L = 50) */
        {"Gray", 1, {0.25f}},        /* 25% de preto */
        {"XYZ ", 3, {0.1f, 0.2f, 0.3f}},
    };
    for (int i = 0; i < 4; ++i) {
        be16(&p, 0x0001), be32(&p, (uint32_t)(2 + 2 + 4 + entries[i].n * 4 + 2));
        be16(&p, 1), be16(&p, 0); /* nome vazio */
        memcpy(p, entries[i].model, 4), p += 4;
        for (int k = 0; k < entries[i].n; ++k) bef(&p, entries[i].v[k]);
        be16(&p, 2);
    }
    be16(&p, 0xC002), be32(&p, 0);
    list = px_swatches_decode(ase, (size_t)(p - ase), &count, err, sizeof err);
    CHECK(list && count == 3);
    if (list && count == 3) {
        CHECK(near_rgb(&list[0], 255, 0, 0, 0));
        CHECK(near_rgb(&list[1], 119, 119, 119, 2)); /* L* 50 ≈ sRGB 119 */
        CHECK(near_rgb(&list[2], 191, 191, 191, 1));
        CHECK(list[0].name[0] == '\0');
    }
    free(list);
    CHECK(px_swatches_decode(ase, 3, &count, err, sizeof err) == NULL);
    CHECK(!px_swatches_encode(in, -1, PX_SWATCH_ACO, &(uint8_t *){NULL}, &(size_t){0}));
}

int main(void) {
    test_history_mode();
    test_background_eraser();
    test_color_replace();
    test_symmetry();
    test_sampled_tip();
    test_pattern_mode();
    test_erase_mask();
    test_red_eye();
    test_livewire();
    test_quick_select();
    test_mask_cache_regression();
    test_library_files();
    test_editor_keys();
    test_editor_history_brush();
    test_editor_erasers();
    test_editor_symmetry_and_tips();
    test_editor_pattern_stamp();
    test_editor_red_eye();
    test_editor_quick_select();
    test_editor_magnetic_lasso();
    test_gradient_stops();
    test_pattern_fill();
    test_pattern_fill_layer();
    test_project_v5();
    test_editor_gradient_and_pattern_fill();
    test_swatch_files();
    printf("Leva 3b: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
