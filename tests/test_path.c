/*
 * test_path.c — caminhos e camadas de forma (especificacao/26): forma serializada
 * validada, cobertura das formas prontas e das regras de preenchimento, caminho que
 * acompanha a camada em mover/girar/espelhar/cortar/redimensionar, histórico e .opx.
 *
 * `ctest -R openpixstudio_path_tests`.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "core/px_fill.h"
#include "core/px_path.h"
#include "editor/edit_compose.h"
#include "editor/edit_layer_mask.h"
#include "editor/edit_shape.h"
#include "io/px_opx.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

static bool near(double a, double b, double tolerance) { return fabs(a - b) <= tolerance; }

static uint8_t cover_at(const PxPath *p, int w, int h, int x, int y) {
    PxMask *m = px_mask_new(w, h);
    px_path_fill_mask(p, m, 0.0f, 0.0f);
    const uint8_t v = m->data[(size_t)y * (size_t)w + (size_t)x];
    px_mask_release(m);
    return v;
}

static void test_encode_decode(void) {
    PxPath *rect = px_path_rect(2, 3, 10, 5, 0);
    CHECK(rect && rect->count == 4 && rect->sub_count == 1 && rect->subs[0].closed);
    const size_t n = px_path_encoded_size(rect);
    CHECK(n == 2 + 2 + 4 * 6);
    float *v = malloc(n * sizeof(float));
    px_path_encode(rect, v);
    PxPath *back = px_path_decode(v, n);
    CHECK(back && px_path_equal(rect, back));
    px_path_release(back);

    CHECK(!px_path_decode(v, n - 1));     /* faltam valores */
    float *extra = malloc((n + 1) * sizeof(float));
    memcpy(extra, v, n * sizeof(float));
    extra[n] = 0.0f;
    CHECK(!px_path_decode(extra, n + 1)); /* sobra no fim */
    free(extra);
    v[0] = 2.0f;
    CHECK(!px_path_decode(v, n)); /* regra desconhecida */
    v[0] = 0.0f;
    v[1] = 0.0f;
    CHECK(!px_path_decode(v, n)); /* nenhum subcaminho */
    v[1] = 1.0f;
    v[6] = NAN;
    CHECK(!px_path_decode(v, n)); /* número não finito */
    v[6] = (float)PX_LAYER_OFFSET_LIMIT * 2.0f;
    CHECK(!px_path_decode(v, n)); /* coordenada além da faixa */
    v[6] = 2.0f;
    v[3] = 4.5f;
    CHECK(!px_path_decode(v, n)); /* contagem fracionária */
    free(v);

    CHECK(!px_path_rect(0, 0, 0, 5, 0));
    CHECK(!px_path_rect(0, 0, 5, 5, -1));
    CHECK(!px_path_ellipse(0, 0, NAN, 5));
    CHECK(!px_path_polygon(0, 0, 10, 2, 0, 0));
    CHECK(!px_path_polygon(0, 0, 10, 5, 1.0f, 0));
    CHECK(!px_path_line(1, 1, 1, 1, 4));
    px_path_release(rect);
}

static void test_coverage(void) {
    PxPath *rect = px_path_rect(5, 5, 10, 10, 0);
    CHECK(near(px_path_area_in(rect, 32, 32), 100.0, 0.01));
    CHECK(cover_at(rect, 32, 32, 5, 5) == 255 && cover_at(rect, 32, 32, 14, 14) == 255);
    CHECK(cover_at(rect, 32, 32, 4, 5) == 0 && cover_at(rect, 32, 32, 15, 15) == 0);
    px_path_release(rect);

    PxPath *half = px_path_rect(5.5f, 5, 10, 10, 0); /* bordas no meio do pixel: meia cobertura */
    const uint8_t edge = cover_at(half, 32, 32, 5, 8);
    CHECK(edge >= 126 && edge <= 129);
    px_path_release(half);

    PxPath *ellipse = px_path_ellipse(4, 4, 40, 20);
    CHECK(near(px_path_area_in(ellipse, 64, 32), 3.14159265 * 20 * 10, 3.14159265 * 200 * 0.01));
    px_path_release(ellipse);

    PxPath *rounded = px_path_rect(2, 2, 20, 20, 5);
    CHECK(rounded->count == 8);
    CHECK(near(px_path_area_in(rounded, 32, 32), 400 - (4 - 3.14159265) * 25, 4.0));
    CHECK(cover_at(rounded, 32, 32, 2, 2) == 0); /* o canto foi arredondado */
    px_path_release(rounded);

    PxPath *hexagon = px_path_polygon(32, 32, 20, 6, 0, 0);
    CHECK(hexagon->count == 6);
    CHECK(near(px_path_area_in(hexagon, 64, 64), 1.5 * sqrt(3.0) * 400, 1039.2 * 0.01));
    px_path_release(hexagon);

    PxPath *pentagon = px_path_polygon(32, 32, 20, 5, 0, 0), *star = px_path_polygon(32, 32, 20, 5, 0.5f, 0);
    CHECK(star->count == 10 && px_path_area_in(star, 64, 64) < px_path_area_in(pentagon, 64, 64) * 0.7);
    CHECK(cover_at(pentagon, 64, 64, 32, 14) > 0 && cover_at(star, 64, 64, 32, 14) > 0); /* ponta para cima */
    px_path_release(pentagon);
    px_path_release(star);

    PxPath *line = px_path_line(4, 10, 24, 10, 4);
    CHECK(near(px_path_area_in(line, 32, 32), 80.0, 0.01));
    px_path_release(line);
}

static void test_fill_rules(void) {
    /* dois quadrados no mesmo sentido: não-zero preenche tudo, par-ímpar abre o furo */
    const float square[] = {
        0, 2,
        1, 4, 0, 0, 0, 0, 0, 0, 20, 0, 20, 0, 20, 0, 20, 20, 20, 20, 20, 20, 0, 20, 0, 20, 0, 20,
        1, 4, 5, 5, 5, 5, 5, 5, 15, 5, 15, 5, 15, 5, 15, 15, 15, 15, 15, 15, 5, 15, 5, 15, 5, 15,
    };
    const size_t n = sizeof square / sizeof square[0];
    PxPath *nonzero = px_path_decode(square, n);
    CHECK(nonzero && near(px_path_area_in(nonzero, 32, 32), 400.0, 0.01));
    float evenodd_values[sizeof square / sizeof square[0]];
    memcpy(evenodd_values, square, sizeof square);
    evenodd_values[0] = 1.0f;
    PxPath *evenodd = px_path_decode(evenodd_values, n);
    CHECK(evenodd && evenodd->rule == PX_PATH_EVENODD && near(px_path_area_in(evenodd, 32, 32), 300.0, 0.01));
    CHECK(cover_at(evenodd, 32, 32, 10, 10) == 0 && cover_at(nonzero, 32, 32, 10, 10) == 255);
    px_path_release(nonzero);
    px_path_release(evenodd);
}

static void test_transform(void) {
    PxPath *rect = px_path_rect(0, 0, 10, 4, 0);
    PxPath *moved = px_path_translated(rect, 3.5, -2);
    float b[4];
    CHECK(px_path_bounds(moved, b) && b[0] == 3.5f && b[1] == -2.0f && b[2] == 13.5f && b[3] == 2.0f);
    const double turn[6] = {0, 1, -1, 0, 4, 0}; /* um quarto de volta no raster 10 × 4 */
    PxPath *turned = px_path_transformed(rect, turn);
    CHECK(px_path_bounds(turned, b) && b[0] == 0.0f && b[1] == 0.0f && b[2] == 4.0f && b[3] == 10.0f);
    const double huge[6] = {1e9, 0, 0, 1e9, 0, 0};
    CHECK(!px_path_transformed(rect, huge));
    px_path_release(rect);
    px_path_release(moved);
    px_path_release(turned);
}

static PxDocument *shape_document(PxPath **path_out) {
    PxDocument *d = px_doc_new(64, 48, px_rgba(255, 255, 255, 255));
    PxFillSpec spec;
    px_fill_spec_default(&spec, PX_FILL_SOLID, px_rgba(255, 0, 0, 255), px_rgba(0, 0, 0, 255));
    PxPath *path = px_path_rect(10, 10, 20, 10, 0);
    CHECK(px_doc_add_shape_layer(d, &spec, path, NULL) == 1);
    px_fill_spec_clear(&spec);
    if (path_out) *path_out = path;
    else px_path_release(path);
    return d;
}

static bool red_at(const PxDocument *d, int x, int y) {
    PxRaster *flat = px_composite(d);
    const uint8_t *p = px_raster_at(flat, x, y);
    const bool red = p[0] == 255 && p[1] == 0 && p[2] == 0;
    px_raster_release(flat);
    return red;
}

static void test_document_geometry(void) {
    PxPath *path;
    PxDocument *d = shape_document(&path);
    const PxLayer *l = &d->layers[1];
    CHECK(l->kind == PX_LAYER_FILL && l->path && strcmp(l->name, "Forma") == 0);
    CHECK(px_doc_validate_structure(d));
    CHECK(red_at(d, 10, 10) && red_at(d, 29, 19) && !red_at(d, 9, 10) && !red_at(d, 30, 19));
    PxPath *read = px_doc_shape_path(d, 1);
    CHECK(px_path_equal(read, path));
    px_path_release(read);
    CHECK(!px_doc_shape_path(d, 0));

    /* mover (o Mover só muda x) e gerar de novo: a forma anda com a camada */
    d->layers[1].x += 5;
    px_doc_refresh_fills(d);
    CHECK(red_at(d, 15, 10) && red_at(d, 34, 19) && !red_at(d, 12, 15));

    /* girar a imagem: (x, y) vai para (H − y, x); retângulo 15..35 × 10..20 vira 28..38 × 15..35 */
    px_doc_rotate(d, 1);
    CHECK(d->width == 48 && d->height == 64);
    CHECK(red_at(d, 28, 15) && red_at(d, 37, 34) && !red_at(d, 27, 20) && !red_at(d, 38, 20));
    /* espelhar na horizontal: x vai para 48 − x; 28..38 vira 10..20 */
    px_doc_flip(d, true);
    CHECK(red_at(d, 10, 15) && red_at(d, 19, 34) && !red_at(d, 20, 20));
    /* cortar em (5, 5): 10..20 × 15..35 vira 5..15 × 10..30 */
    px_doc_crop(d, px_rect(5, 5, 30, 40));
    CHECK(red_at(d, 5, 10) && red_at(d, 14, 29) && !red_at(d, 15, 20) && !red_at(d, 10, 30));
    /* dobrar o tamanho: 10..30 × 20..60 */
    px_doc_resize_image(d, 60, 80, PX_RESAMPLE_BILINEAR);
    CHECK(d->layers[1].path != NULL);
    CHECK(red_at(d, 10, 20) && red_at(d, 29, 59) && !red_at(d, 9, 40) && !red_at(d, 30, 40));
    CHECK(px_doc_validate_structure(d));

    /* o caminho não vale numa camada de pixels */
    d->layers[0].path = px_path_retain(path);
    CHECK(!px_doc_validate_structure(d));
    px_path_release(d->layers[0].path);
    d->layers[0].path = NULL;
    px_path_release(path);
    px_doc_free(d);
}

static void test_snapshot_and_file(void) {
    PxDocument *d = shape_document(NULL);
    PxDocument *before = px_doc_snapshot(d);
    const uint64_t print = px_doc_fingerprint(before);
    PxPath *ellipse = px_path_ellipse(5, 5, 30, 30);
    CHECK(px_doc_set_shape_path(d, 1, ellipse));
    CHECK(px_doc_fingerprint(before) == print); /* o estado guardado não mudou */
    CHECK(px_doc_fingerprint(d) != print);
    CHECK(!px_doc_set_shape_path(d, 0, ellipse)); /* camada de pixels */

    uint8_t *data = NULL;
    size_t size = 0;
    CHECK(px_opx_encode(d, &data, &size));
    char err[128];
    PxDocument *back = px_opx_decode(data, size, err, sizeof err);
    CHECK(back && back->layer_count == 2 && back->layers[1].path);
    if (back) {
        PxPath *a = px_doc_shape_path(d, 1), *b = px_doc_shape_path(back, 1);
        CHECK(px_path_equal(a, b));
        CHECK(memcmp(d->layers[1].pixels->data, back->layers[1].pixels->data, px_raster_bytes(d->layers[1].pixels)) == 0);
        px_path_release(a);
        px_path_release(b);
        px_doc_free(back);
    }
    CHECK(!px_opx_decode(data, size - 9, err, sizeof err)); /* cortado no meio do caminho */
    free(data);
    px_path_release(ellipse);
    px_doc_free(before);
    px_doc_free(d);
}

static void test_editor(void) {
    Editor ed;
    editor_init(&ed, NULL);
    editor_new_document(&ed, 40, 30, px_rgba(255, 255, 255, 255), 72);
    Session *s = editor_session(&ed);
    const int states = s->history.current;

    const float rect[] = {4, 4, 10, 8, 2}, polygon[] = {20, 15, 8, 6, 0, 0}, bad_polygon[] = {20, 15, 8, 2.5f, 0, 0};
    PxPath *p = edit_shape_build(ED_SHAPE_RECT, rect, 5);
    CHECK(p && p->count == 8);
    CHECK(!edit_shape_build(ED_SHAPE_RECT, rect, 4));
    CHECK(!edit_shape_build(ED_SHAPE_POLYGON, bad_polygon, 6));
    PxPath *hexagon = edit_shape_build(ED_SHAPE_POLYGON, polygon, 6);
    CHECK(hexagon && hexagon->count == 6);

    const float blue[4] = {0, 0, 1, 1}, invalid[4] = {0, 0, 2, 1};
    CHECK(edit_shape_add(&ed, p, invalid, "x") < 0);
    CHECK(s->history.current == states);
    const int index = edit_shape_add(&ed, p, blue, "Botão");
    s = editor_session(&ed);
    CHECK(index == 1 && s->history.current == states + 1);
    CHECK(strcmp(s->doc->layers[1].name, "Botão") == 0 && s->doc->layers[1].fill->color[2] == 1.0f);
    CHECK(!edit_shape_set_path(&ed, index, p)); /* o mesmo caminho: nada a gravar */
    CHECK(s->history.current == states + 1);
    CHECK(edit_shape_set_path(&ed, index, hexagon));
    CHECK(s->history.current == states + 2);
    CHECK(!edit_shape_set_path(&ed, 0, hexagon)); /* camada de pixels */

    s->doc->layers[1].locked = true;
    CHECK(!edit_shape_set_path(&ed, index, p));
    s->doc->layers[1].locked = false;

    /* trocar o preenchimento mantém o caminho; rasterizar o solta */
    PxFillSpec red = *s->doc->layers[1].fill;
    red.color[0] = 1.0f;
    red.color[2] = 0.0f;
    CHECK(edit_fill_layer_set(&ed, index, &red));
    CHECK(s->doc->layers[1].path && s->history.current == states + 3);
    s->doc->active = index;
    CHECK(edit_layer_rasterize(&ed));
    CHECK(s->doc->layers[1].kind == PX_LAYER_RASTER && !s->doc->layers[1].path);
    CHECK(session_undo(s) && s->doc->layers[1].path);
    CHECK(session_undo(s));

    CHECK(session_undo(s));
    PxPath *now = px_doc_shape_path(s->doc, 1);
    CHECK(px_path_equal(now, p));
    px_path_release(now);
    CHECK(session_undo(s));
    CHECK(s->doc->layer_count == 1);

    px_path_release(p);
    px_path_release(hexagon);
    editor_free(&ed);
}

static void test_projection_outline_contains(void) {
    PxPath *rect = px_path_rect(10, 10, 20, 10, 0);
    /* afim pela projetiva = a mesma coisa que px_path_transformed */
    const double affine[6] = {2, 0, 0, 3, 5, -4}, projective[9] = {2, 0, 5, 0, 3, -4, 0, 0, 1};
    PxPath *a = px_path_transformed(rect, affine), *b = px_path_projected(rect, projective);
    CHECK(a && b && px_path_equal(a, b));
    px_path_release(a);
    px_path_release(b);
    /* perspectiva: o denominador divide; atrás do horizonte (w ≤ 0) recusa */
    const double persp[9] = {1, 0, 0, 0, 1, 0, 0.01, 0, 1}, behind[9] = {1, 0, 0, 0, 1, 0, -0.1, 0, 1};
    PxPath *c = px_path_projected(rect, persp);
    CHECK(c && fabsf(c->points[1].x - 30.0f / 1.3f) < 1e-3f && fabsf(c->points[1].y - 10.0f / 1.3f) < 1e-3f);
    px_path_release(c);
    CHECK(!px_path_projected(rect, behind));

    /* contorno: retângulo fechado = 4 trechos retos (8 pontos); subcaminho aberto não fecha */
    float *buf = NULL;
    int cap = 0;
    CHECK(px_path_outline(rect, &buf, &cap) == 8);
    const float open_values[] = {0, 1, 0, 3, 0, 0, 0, 0, 0, 0, 10, 0, 10, 0, 10, 0, 10, 10, 10, 10, 10, 10};
    PxPath *open = px_path_decode(open_values, sizeof open_values / sizeof open_values[0]);
    CHECK(open && px_path_outline(open, &buf, &cap) == 4);
    PxPath *ellipse = px_path_ellipse(0, 0, 40, 40);
    const int n = px_path_outline(ellipse, &buf, &cap);
    CHECK(n > 16 && n % 2 == 0 && n <= cap);
    free(buf);

    CHECK(px_path_contains(rect, 15.5f, 15.5f) && px_path_contains(rect, 10.0f, 10.0f));
    CHECK(!px_path_contains(rect, 9.5f, 15.0f) && !px_path_contains(rect, 15.0f, 20.5f));
    CHECK(!px_path_contains(rect, NAN, 15.0f));
    px_path_release(open);
    px_path_release(ellipse);
    px_path_release(rect);
}

static void click(Editor *ed, float x, float y, int mods) {
    editor_pointer_press(ed, x, y, ED_BUTTON_PRIMARY, mods);
    editor_pointer_release(ed, x, y, ED_BUTTON_PRIMARY, mods);
}

static void drag_to(Editor *ed, float x0, float y0, float x1, float y1, int mods) {
    editor_pointer_press(ed, x0, y0, ED_BUTTON_PRIMARY, mods);
    editor_pointer_move(ed, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, mods, true);
    editor_pointer_move(ed, x1, y1, mods, true);
    editor_pointer_release(ed, x1, y1, ED_BUTTON_PRIMARY, mods);
}

static PxPathPoint point_of(Session *s, int layer, int k) {
    PxPath *p = px_doc_shape_path(s->doc, layer);
    PxPathPoint q = p && k < p->count ? p->points[k] : (PxPathPoint){NAN, NAN, NAN, NAN, NAN, NAN};
    px_path_release(p);
    return q;
}

static int points_of(Session *s, int layer) {
    PxPath *p = px_doc_shape_path(s->doc, layer);
    const int n = p ? p->count : -1;
    px_path_release(p);
    return n;
}

static void test_pen_and_direct_selection(void) {
    Editor ed;
    editor_init(&ed, NULL);
    editor_new_document(&ed, 64, 48, px_rgba(255, 255, 255, 255), 72);
    ed.prefs.snap = false;
    ed.ts.fg = px_rgba(0, 0, 255, 255);
    Session *s = editor_session(&ed);
    s->view = (View){1.0f, 0.0f, 0.0f}; /* tela = imagem */

    /* Caneta no modo Forma: três cliques e clique no primeiro ponto = camada de forma */
    ed.ts.pen_shape = true;
    editor_set_tool(&ed, TOOL_PEN);
    int states = s->history.current;
    click(&ed, 10, 10, 0);
    click(&ed, 40, 10, 0);
    click(&ed, 40, 30, 0);
    click(&ed, 10, 10, 0);
    s = editor_session(&ed);
    CHECK(s->doc->layer_count == 2 && s->doc->layers[1].path && s->history.current == states + 1);
    CHECK(points_of(s, 1) == 3 && !s->doc->selection);
    CHECK(px_doc_sample(s->doc, 35, 14, true).b == 255 && px_doc_sample(s->doc, 35, 14, true).r == 0);
    CHECK(px_doc_sample(s->doc, 12, 25, true).r == 255); /* fora do triângulo: o fundo branco */
    /* dois pontos na mesma reta não fecham área: nada muda */
    click(&ed, 5, 40, 0);
    click(&ed, 30, 40, 0);
    CHECK(editor_key(&ed, ED_KEY_ENTER, 0));
    CHECK(s->doc->layer_count == 2 && s->history.current == states + 1);

    /* Seleção direta: arrastar a âncora (40, 30) para (50, 40) */
    editor_set_tool(&ed, TOOL_DIRECT_SELECT);
    drag_to(&ed, 40, 30, 50, 40, 0);
    PxPathPoint q = point_of(s, 1, 2);
    CHECK(q.x == 50.0f && q.y == 40.0f && q.in_x == 50.0f && q.out_y == 40.0f);
    CHECK(s->history.current == states + 2 && strcmp(s->history.entries[s->history.current].label, "Editar ponto") == 0);
    /* Shift prende no eixo dominante */
    drag_to(&ed, 50, 40, 56, 42, ED_MOD_SHIFT);
    q = point_of(s, 1, 2);
    CHECK(q.x == 56.0f && q.y == 40.0f);
    /* Alt+arrastar puxa alças simétricas */
    drag_to(&ed, 40, 10, 46, 4, ED_MOD_ALT);
    q = point_of(s, 1, 1);
    CHECK(q.out_x == 46.0f && q.out_y == 4.0f && q.in_x == 34.0f && q.in_y == 16.0f);
    /* alça de saída do ponto escolhido: ponto suave, a de entrada segue a direção com o próprio comprimento */
    drag_to(&ed, 46, 4, 40, 0, 0);
    q = point_of(s, 1, 1);
    CHECK(q.out_x == 40.0f && q.out_y == 0.0f && fabsf(q.in_x - 40.0f) < 1e-3f && fabsf(q.in_y - 18.4853f) < 1e-3f);
    /* Alt+clique na âncora: vira canto */
    click(&ed, 40, 10, ED_MOD_ALT);
    q = point_of(s, 1, 1);
    CHECK(q.in_x == 40.0f && q.out_x == 40.0f && q.in_y == 10.0f && q.out_y == 10.0f);
    const int before_move = s->history.current;
    /* arrastar dentro da forma move o caminho inteiro */
    drag_to(&ed, 30, 15, 33, 17, 0);
    q = point_of(s, 1, 0);
    CHECK(q.x == 13.0f && q.y == 12.0f && s->history.current == before_move + 1);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Mover forma") == 0);
    /* clique sem arrastar não grava; clique no vazio solta o ponto */
    click(&ed, 13, 12, 0);
    CHECK(s->history.current == before_move + 1);
    click(&ed, 2, 46, 0);
    CHECK(!editor_key(&ed, ED_KEY_RIGHT, 0)); /* sem ponto escolhido, a seta não é da ferramenta */
    /* seta move o ponto escolhido; Delete o apaga */
    click(&ed, 13, 12, 0);
    CHECK(editor_key(&ed, ED_KEY_RIGHT, ED_MOD_SHIFT));
    CHECK(point_of(s, 1, 0).x == 23.0f);
    CHECK(editor_key(&ed, ED_KEY_DELETE, 0));
    CHECK(points_of(s, 1) == 2);
    /* camada bloqueada: o gesto não muda nada */
    const int locked_at = s->history.current;
    s->doc->layers[1].locked = true;
    drag_to(&ed, 43, 12, 48, 12, 0);
    CHECK(s->history.current == locked_at && point_of(s, 1, 0).x == 43.0f);
    s->doc->layers[1].locked = false;
    /* desfazer volta ponto a ponto */
    CHECK(session_undo(s));
    CHECK(points_of(s, 1) == 3);
    editor_free(&ed);
}

static void test_shape_transform(void) {
    Editor ed;
    editor_init(&ed, NULL);
    editor_new_document(&ed, 80, 60, px_rgba(255, 255, 255, 255), 72);
    Session *s = editor_session(&ed);
    PxPath *rect = px_path_rect(10, 10, 20, 10, 0);
    const float red[4] = {1, 0, 0, 1};
    CHECK(edit_shape_add(&ed, rect, red, "R") == 1);
    const int states = s->history.current;
    /* os cantos da própria caixa: nada a gravar */
    const double same[8] = {10, 10, 30, 10, 30, 20, 10, 20};
    CHECK(edit_shape_transform_quad(&ed, same) && s->history.current == states);
    /* dobrar a partir do canto superior esquerdo */
    const double twice[8] = {10, 10, 50, 10, 50, 30, 10, 30};
    PxRaster *preview = edit_shape_transform_quad_preview(&ed, twice);
    CHECK(preview && preview->width == 80);
    px_raster_release(preview);
    CHECK(s->history.current == states); /* a prévia não muda o documento */
    CHECK(edit_shape_transform_quad(&ed, twice) && s->history.current == states + 1);
    PxPath *now = px_doc_shape_path(s->doc, 1);
    float b[4];
    CHECK(px_path_bounds(now, b) && b[0] == 10.0f && b[2] == 50.0f && b[3] == 30.0f);
    px_path_release(now);
    CHECK(strcmp(s->history.entries[s->history.current].label, "Transformar forma") == 0);
    /* cantos cruzados e camada que não é forma: recusa sem estado */
    const double crossed[8] = {10, 10, 50, 30, 50, 10, 10, 30};
    CHECK(!edit_shape_transform_quad(&ed, crossed) && s->history.current == states + 1);
    s->doc->active = 0;
    CHECK(!edit_shape_transform_quad(&ed, twice) && s->history.current == states + 1);
    s->doc->active = 1;
    s->doc->layers[1].locked = true;
    CHECK(!edit_shape_transform_quad(&ed, same));
    s->doc->layers[1].locked = false;
    px_path_release(rect);
    editor_free(&ed);
}

int main(void) {
    run_test("caminho: forma serializada validada", test_encode_decode);
    run_test("caminho: cobertura das formas prontas", test_coverage);
    run_test("caminho: não-zero e par-ímpar", test_fill_rules);
    run_test("caminho: transformação e limites", test_transform);
    run_test("forma: mover, girar, espelhar, cortar, redimensionar", test_document_geometry);
    run_test("forma: estado guardado intacto e .opx 8", test_snapshot_and_file);
    run_test("forma: operações do editor e histórico", test_editor);
    run_test("caminho: projetiva, contorno e ponto dentro", test_projection_outline_contains);
    run_test("forma: caneta no modo Forma e seleção direta", test_pen_and_direct_selection);
    run_test("forma: transformação livre", test_shape_transform);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
