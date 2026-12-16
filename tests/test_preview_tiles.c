/*
 * test_preview_tiles.c — prévia de efeito em blocos (editor/preview.c): para todo efeito
 * de alcance finito, a prévia calculada bloco a bloco dá o mesmo que px_effect_apply na
 * camada inteira (com e sem seleção, camada deslocada); em fatias com limite de tempo, os
 * blocos da vista vêm primeiro, trocar parâmetros no meio refaz tudo, confirmar termina e
 * grava um estado, cancelar devolve o original; efeitos não locais seguem inteiros.
 *
 * `ctest -R openpixstudio_preview_tests`.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_effect.h"
#include "editor/editor.h"
#include "editor/preview.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

/* Camada maior que um bloco (3 × 2 blocos de 512), deslocada e saindo do documento. */
#define DW 1200
#define DH 900
#define LW 1150
#define LH 800
#define LX (-37)
#define LY 61

/* Textura com bordas, degradês e alfa variado: desfoques e filtros de borda mudam tudo. */
static PxRaster *texture(int w, int h) {
    PxRaster *r = px_raster_new(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = px_raster_at(r, x, y);
            unsigned v = (unsigned)(x * 7919u + y * 104729u);
            v ^= v >> 13;
            p[0] = (uint8_t)((x / 9 + y / 13) % 2 ? 230 : 20);
            p[1] = (uint8_t)(x * 255 / w);
            p[2] = (uint8_t)(v & 0xff);
            p[3] = (uint8_t)(((x / 31 + y / 17) % 3) ? 255 : 140);
        }
    return r;
}

static Session *setup(Editor *ed) {
    editor_init(ed, NULL);
    editor_new_document(ed, DW, DH, px_rgba(0, 0, 0, 0), 72);
    editor_set_viewport(ed, 400, 300);
    Session *s = editor_session(ed);
    px_layer_set_content(px_doc_active_layer(s->doc), texture(LW, LH), NULL, LX, LY);
    session_commit(s, "Conteúdo");
    return s;
}

/* Seleção suave: um retângulo com borda em degradê, dentro de parte da camada. */
static void select_soft(Session *s, int x0, int y0, int x1, int y1) {
    PxMask *m = px_mask_new(DW, DH);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            int edge = px_mini(px_mini(x - x0, x1 - 1 - x), px_mini(y - y0, y1 - 1 - y));
            m->data[(size_t)y * DW + (size_t)x] = (uint8_t)px_mini(255, 40 + edge * 20);
        }
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
}

static int worst_diff(const PxRaster *a, const PxRaster *b) {
    if (a->width != b->width || a->height != b->height) return 256;
    int worst = 0;
    for (size_t i = 0; i < px_raster_bytes(a); ++i) worst = px_maxi(worst, abs((int)a->data[i] - (int)b->data[i]));
    return worst;
}

/* Referência: o efeito na camada inteira, numa cópia do documento. */
static PxRaster *reference(const Session *s, const PxEffect *fx, const PxRaster *original) {
    PxDocument *copy = px_doc_snapshot(s->doc);
    PxRaster *out = NULL;
    if (px_effect_apply(copy, copy->active, original, fx)) out = px_raster_retain(copy->layers[copy->active].pixels);
    px_doc_free(copy);
    return out;
}

/* Raios pequenos: o teste percorre o catálogo inteiro. */
static void small_radii(PxEffect *e) {
    static const char *radii[] = {"radius", "shadow_radius", "highlight_radius"};
    for (size_t i = 0; i < PX_ARRAY_LEN(radii); ++i)
        if (px_effect_param_index(e->kind, radii[i]) >= 0 && px_effect_get(e, radii[i]) > 4.0f)
            px_effect_set(e, radii[i], 4.0f);
}

/* Cada efeito de alcance finito: prévia em blocos == efeito inteiro. Pontuais: exatos. Com
 * vizinhança: a soma corrida do desfoque arredonda conforme o início da linha, e tirar a
 * pré-multiplicação amplia isso nos pixels semitransparentes (até 2 níveis). O resultado
 * não depende da vista nem do tempo: cada bloco lê só o original. */
static void check_catalog(Editor *ed, Session *s, const char *what) {
    int tiled = 0;
    for (int k = 0; k < PX_FX_COUNT; ++k) {
        if (!preview_begin(ed, (PxEffectKind)k)) {
            CHECK(false);
            continue;
        }
        EffectPreview *p = &ed->preview;
        small_radii(&p->fx);
        const PxRaster *original = p->original;
        PxRaster *want = reference(s, &p->fx, original);
        preview_update(ed);
        const PxLayer *l = px_doc_active_layer(s->doc);
        int reach = px_effect_reach(&p->fx);
        if (reach >= 0 && p->todo) ++tiled;
        CHECK(p->pending == 0);
        int worst = want ? worst_diff(want, l->pixels) : 256;
        int allowed = reach > 0 ? 2 : 0;
        if (worst > allowed)
            printf("  %s: %s difere da camada inteira (alcance %d, diferença %d)\n", what,
                   px_effect_info((PxEffectKind)k)->id, reach, worst);
        CHECK(worst <= allowed);
        preview_cancel(ed);
        CHECK(px_doc_active_layer(s->doc)->pixels == original); /* cancelar devolve o mesmo raster */
        px_raster_release(want);
    }
    CHECK(tiled > 40); /* a maior parte do catálogo passa pelos blocos */
}

static void test_catalog_matches_whole_layer(void) {
    Editor ed;
    Session *s = setup(&ed);
    int states = s->history.count;
    check_catalog(&ed, s, "sem seleção");
    select_soft(s, 300, 200, 820, 610);
    check_catalog(&ed, s, "com seleção");
    CHECK(s->history.count == states); /* prévias canceladas não gravam nada */
    editor_free(&ed);
}

/* Com seleção, só os blocos que a tocam são calculados; o resto da camada fica intacto. */
static void test_selection_limits_region(void) {
    Editor ed;
    Session *s = setup(&ed);
    select_soft(s, 600, 500, 700, 560);
    CHECK(preview_begin(&ed, PX_FX_GAUSSIAN_BLUR));
    EffectPreview *p = &ed.preview;
    CHECK(p->region.x == 600 - LX && p->region.y == 500 - LY && p->region.w == 100 && p->region.h == 60);
    preview_update(&ed);
    CHECK(p->tiles_x == 1 && p->tiles_y == 1);
    const PxLayer *l = px_doc_active_layer(s->doc);
    CHECK(memcmp(px_raster_at(l->pixels, 0, 0), px_raster_at(p->original, 0, 0), 4) == 0);
    CHECK(memcmp(px_raster_at(l->pixels, 650 - LX, 530 - LY), px_raster_at(p->original, 650 - LX, 530 - LY), 4) != 0);
    preview_cancel(&ed);

    /* seleção fora da camada: nada a calcular, a camada não muda */
    px_doc_apply_selection(s->doc, NULL, PX_SEL_REPLACE);
    PxMask *m = px_mask_new(DW, DH);
    for (int y = 0; y < 40; ++y) memset(m->data + (size_t)y * DW, 255, DW); /* acima da camada (LY = 61) */
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    CHECK(preview_begin(&ed, PX_FX_MEDIAN));
    preview_update(&ed);
    CHECK(ed.preview.region.w == 0 && ed.preview.pending == 0);
    CHECK(worst_diff(px_doc_active_layer(s->doc)->pixels, ed.preview.original) == 0);
    preview_cancel(&ed);
    editor_free(&ed);
}

/* Fatias: a vista primeiro, trocar parâmetros no meio, confirmar termina e grava um estado. */
static void test_progressive_slices(void) {
    Editor ed;
    Session *s = setup(&ed);
    int states = s->history.count;
    /* vista 400 × 300 a 100 % centrada em (900, 650) do documento: bloco (1, 1) da camada */
    s->view.zoom = 1.0f;
    s->view.pan_x = 200.0f - 900.0f;
    s->view.pan_y = 150.0f - 650.0f;
    CHECK(preview_begin(&ed, PX_FX_MEDIAN));
    EffectPreview *p = &ed.preview;
    px_effect_set(&p->fx, "radius", 6);
    CHECK(!preview_step(&ed, 1)); /* nada pendente ainda: só liga as fatias de 1 ms */
    preview_update(&ed);
    CHECK(p->tiles_x == 3 && p->tiles_y == 2);
    CHECK(p->pending > 0 && p->pending < 6);
    int seen = ((650 - LY) / 512) * p->tiles_x + (900 - LX) / 512;
    CHECK(p->todo[seen] == 0); /* o bloco no centro da vista veio primeiro */

    /* trocar o raio no meio: todos os blocos voltam a faltar */
    px_effect_set(&p->fx, "radius", 3);
    PxRaster *want = reference(s, &p->fx, p->original);
    preview_update(&ed);
    CHECK(p->pending > 0);
    int steps = 0;
    while (preview_step(&ed, 1) && steps < 100) ++steps;
    CHECK(steps >= 1 && steps < 100 && p->pending == 0);
    CHECK(worst_diff(want, px_doc_active_layer(s->doc)->pixels) <= 2);
    /* em fatias ou de uma vez, com outra vista: o mesmo resultado, byte a byte */
    PxRaster *sliced = px_raster_clone(px_doc_active_layer(s->doc)->pixels);
    s->view.pan_x = s->view.pan_y = 0.0f;
    CHECK(!preview_step(&ed, 0));
    px_effect_set(&p->fx, "radius", 4);
    preview_update(&ed);
    px_effect_set(&p->fx, "radius", 3);
    preview_update(&ed);
    CHECK(p->pending == 0 && worst_diff(sliced, px_doc_active_layer(s->doc)->pixels) == 0);
    px_raster_release(sliced);
    CHECK(!preview_step(&ed, 1));

    /* de novo no meio, agora confirmando: termina os blocos e grava um estado só */
    px_effect_set(&p->fx, "radius", 5);
    PxRaster *want5 = reference(s, &p->fx, p->original);
    const PxRaster *original = p->original;
    PxRaster *keep = px_raster_retain((PxRaster *)original);
    preview_update(&ed);
    CHECK(p->pending > 0);
    preview_commit(&ed);
    CHECK(!ed.preview.active && ed.preview.todo == NULL);
    CHECK(s->history.count == states + 1);
    CHECK(worst_diff(want5, px_doc_active_layer(s->doc)->pixels) <= 2);
    CHECK(session_undo(s));
    CHECK(worst_diff(keep, px_doc_active_layer(s->doc)->pixels) == 0);
    px_raster_release(keep);
    px_raster_release(want5);
    px_raster_release(want);

    /* cancelar no meio devolve o original; desligar a prévia também */
    CHECK(preview_begin(&ed, PX_FX_GAUSSIAN_BLUR));
    p = &ed.preview;
    CHECK(p->budget_ms == 0); /* cada prévia começa calculando tudo de uma vez */
    preview_step(&ed, 1);
    px_effect_set(&p->fx, "radius", 9);
    preview_update(&ed);
    p->enabled = false;
    preview_update(&ed);
    CHECK(px_doc_active_layer(s->doc)->pixels == p->original && p->pending == 0);
    CHECK(!preview_step(&ed, 1));
    p->enabled = true;
    preview_update(&ed);
    original = p->original;
    preview_cancel(&ed);
    CHECK(px_doc_active_layer(s->doc)->pixels == original);
    CHECK(s->history.count == states + 1);
    editor_free(&ed);
}

/* Efeitos não locais (equalizar, vinheta) e Média com seleção continuam na camada inteira. */
static void test_global_effects_whole_layer(void) {
    Editor ed;
    Session *s = setup(&ed);
    const PxEffectKind global[] = {PX_FX_EQUALIZE, PX_FX_VIGNETTE};
    for (size_t i = 0; i < PX_ARRAY_LEN(global); ++i) {
        CHECK(preview_begin(&ed, global[i]));
        CHECK(px_effect_reach(&ed.preview.fx) < 0);
        PxRaster *want = reference(s, &ed.preview.fx, ed.preview.original);
        preview_step(&ed, 1);
        preview_update(&ed);
        CHECK(ed.preview.todo == NULL && ed.preview.pending == 0);
        CHECK(worst_diff(want, px_doc_active_layer(s->doc)->pixels) == 0);
        preview_cancel(&ed);
        px_raster_release(want);
    }
    editor_free(&ed);
}

int main(void) {
    run_test("prévia: catálogo em blocos igual à camada inteira", test_catalog_matches_whole_layer);
    run_test("prévia: seleção limita a região", test_selection_limits_region);
    run_test("prévia: fatias, vista primeiro, confirmar e cancelar", test_progressive_slices);
    run_test("prévia: efeitos não locais na camada inteira", test_global_effects_whole_layer);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
