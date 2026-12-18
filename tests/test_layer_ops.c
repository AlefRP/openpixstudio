/*
 * test_layer_ops.c — editor e arquivo: operações de seleção, máscara de camada,
 * mesclar visíveis, camadas geradas e o formato .opx versão 2.
 *
 * Executável próprio: `ctest -R openpixstudio_layer_ops_tests`.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/px_composite.h"
#include "editor/edit_layer_mask.h"
#include "editor/edit_ops.h"
#include "editor/edit_selection.h"
#include "io/px_io.h"

int g_checks = 0;
int g_failures = 0;

void run_test(const char *name, TestFn fn) {
    int before = g_failures;
    fn();
    printf("%s %s\n", g_failures == before ? "[ok]   " : "[FALHA]", name);
}

static void setup(Editor *ed, int w, int h) {
    editor_init(ed, NULL);
    editor_new_document(ed, w, h, px_rgba(255, 255, 255, 255), 72);
}

static void select_rect(Editor *ed, PxRect r) {
    Session *s = editor_session(ed);
    PxMask *m = px_mask_new(s->doc->width, s->doc->height);
    px_mask_fill_rect(m, r);
    px_doc_apply_selection(s->doc, m, PX_SEL_REPLACE);
    session_commit(s, "Selecionar");
}

static const char *last_label(const Session *s) { return s->history.entries[s->history.current].label; }

/* ---------------------------------------------------------------------------
 * Seleção
 * ------------------------------------------------------------------------- */

static void test_selection_operations(void) {
    Editor ed;
    setup(&ed, 40, 40);
    Session *s = editor_session(&ed);
    int states = s->history.count;

    CHECK(!edit_selection_expand(&ed, 2.0f)); /* sem seleção: nada acontece */
    CHECK(s->history.count == states && strstr(ed.status, "seleção") != NULL);

    select_rect(&ed, px_rect(10, 10, 20, 20));
    states = s->history.count;
    CHECK(edit_selection_expand(&ed, 3.0f));
    PxRect b;
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 7 && b.w == 26);
    CHECK(s->history.count == states + 1 && strcmp(last_label(s), "Expandir seleção") == 0);

    CHECK(edit_selection_contract(&ed, 3.0f));
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 10 && b.w == 20);

    edit_undo(&ed); /* volta à seleção expandida */
    CHECK(px_doc_selection_bounds(s->doc, &b) && b.x == 7 && b.w == 26);
    edit_redo(&ed);

    CHECK(edit_selection_feather(&ed, 2.0f));
    CHECK(px_mask_get(s->doc->selection, 9, 20) > 0 && px_mask_get(s->doc->selection, 9, 20) < 255);
    CHECK(edit_selection_border(&ed, 4.0f));
    CHECK(px_mask_get(s->doc->selection, 20, 20) == 0);

    /* valores fora da faixa e gesto em andamento são recusados sem gravar estado */
    states = s->history.count;
    CHECK(!edit_selection_expand(&ed, 0.0f) && !edit_selection_expand(&ed, 9999.0f) && !edit_selection_feather(&ed, NAN));
    ed.dragging = true;
    CHECK(!edit_selection_expand(&ed, 2.0f));
    ed.dragging = false;
    CHECK(s->history.count == states);

    /* contrair até sumir remove a seleção e avisa */
    CHECK(edit_selection_contract(&ed, 200.0f));
    CHECK(s->doc->selection == NULL && strstr(ed.status, "vazia") != NULL);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Máscara de camada
 * ------------------------------------------------------------------------- */

static void test_layer_mask_operations(void) {
    Editor ed;
    setup(&ed, 16, 16);
    Session *s = editor_session(&ed);
    edit_layer_new(&ed);
    ed.ts.fg = px_rgba(255, 0, 0, 255);
    edit_fill(&ed, false); /* camada de cima toda vermelha */
    int states = s->history.count;

    CHECK(!edit_layer_mask_remove(&ed) && !edit_layer_mask_invert(&ed) && !edit_layer_mask_to_selection(&ed));
    CHECK(s->history.count == states);

    select_rect(&ed, px_rect(0, 0, 8, 16));
    states = s->history.count;
    CHECK(edit_layer_mask_add(&ed, PX_MASK_FROM_SELECTION));
    CHECK(s->history.count == states + 1);
    PxRaster *c = px_composite(s->doc);
    CHECK(px_raster_at(c, 2, 2)[1] == 0 && px_raster_at(c, 12, 2)[1] == 255); /* direita: aparece o fundo */
    px_raster_release(c);
    CHECK(!edit_layer_mask_add(&ed, PX_MASK_REVEAL_ALL)); /* já tem */

    CHECK(edit_layer_mask_set_enabled(&ed, false));
    CHECK(!edit_layer_mask_set_enabled(&ed, false)); /* já estava: nada a gravar */
    c = px_composite(s->doc);
    CHECK(px_raster_at(c, 12, 2)[1] == 0);
    px_raster_release(c);
    CHECK(edit_layer_mask_set_enabled(&ed, true));

    CHECK(edit_layer_mask_invert(&ed));
    c = px_composite(s->doc);
    CHECK(px_raster_at(c, 2, 2)[1] == 255 && px_raster_at(c, 12, 2)[1] == 0);
    px_raster_release(c);

    edit_undo(&ed); /* desfaz o inverter */
    c = px_composite(s->doc);
    CHECK(px_raster_at(c, 2, 2)[1] == 0);
    px_raster_release(c);
    edit_redo(&ed);

    /* preencher respeita a seleção (metade esquerda): tudo fica visível */
    CHECK(edit_layer_mask_fill(&ed, 255));
    c = px_composite(s->doc);
    CHECK(px_raster_at(c, 2, 2)[1] == 0 && px_raster_at(c, 12, 2)[1] == 0);
    px_raster_release(c);

    edit_deselect(&ed);
    CHECK(edit_layer_mask_to_selection(&ed) && s->doc->selection != NULL);

    /* camada bloqueada recusa tudo */
    px_doc_active_layer(s->doc)->locked = true;
    states = s->history.count;
    CHECK(!edit_layer_mask_apply(&ed) && !edit_layer_mask_remove(&ed) && !edit_layer_mask_fill(&ed, 0));
    CHECK(s->history.count == states && strstr(ed.status, "bloqueada") != NULL);
    px_doc_active_layer(s->doc)->locked = false;

    CHECK(edit_layer_mask_fill(&ed, 0)); /* com a seleção inteira: esconde tudo */
    CHECK(edit_layer_mask_apply(&ed));
    CHECK(px_doc_active_layer(s->doc)->mask == NULL);
    CHECK(px_raster_at(px_doc_active_layer(s->doc)->pixels, 3, 3)[3] == 0); /* gravado no alfa */
    CHECK(strcmp(last_label(s), "Aplicar máscara de camada") == 0);
    editor_free(&ed);
}

static void test_merge_visible_and_rasterize(void) {
    Editor ed;
    setup(&ed, 8, 8);
    Session *s = editor_session(&ed);
    CHECK(!edit_layer_merge_visible(&ed) && strstr(ed.status, "duas camadas") != NULL);
    edit_layer_new(&ed);
    ed.ts.fg = px_rgba(0, 0, 255, 255);
    edit_fill(&ed, false);
    edit_layer_set_opacity(&ed, 1, 0.5f); /* alteração contínua pendente */
    CHECK(ed.pending_label != NULL);

    PxRaster *before = px_composite(s->doc);
    int states = s->history.count;
    CHECK(edit_layer_merge_visible(&ed));
    CHECK(ed.pending_label == NULL && s->history.count == states + 2); /* opacidade e mesclagem: dois estados */
    CHECK(s->doc->layer_count == 1);
    PxRaster *after = px_composite(s->doc);
    CHECK(memcmp(before->data, after->data, px_raster_bytes(before)) == 0);
    px_raster_release(before);
    px_raster_release(after);
    edit_undo(&ed);
    CHECK(s->doc->layer_count == 2);
    edit_redo(&ed);

    /* camada gerada: pintar é recusado até rasterizar */
    CHECK(!edit_layer_rasterize(&ed)); /* camada comum */
    px_layer_set_source(px_doc_active_layer(s->doc), "{\"kind\":\"text\",\"text\":\"OpenPix Studio\"}");
    session_commit(s, "Texto");
    states = s->history.count;
    edit_fill(&ed, false);
    CHECK(s->history.count == states);
    CHECK(edit_layer_rasterize(&ed) && px_doc_active_layer(s->doc)->source == NULL);
    edit_fill(&ed, false);
    CHECK(s->history.count == states + 2);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Projeto .opx versão 2
 * ------------------------------------------------------------------------- */

static uint32_t file_version(const uint8_t *data) {
    return (uint32_t)data[4] | (uint32_t)data[5] << 8 | (uint32_t)data[6] << 16 | (uint32_t)data[7] << 24;
}

static void test_apx_layer_extras_roundtrip(void) {
    PxDocument *d = px_doc_new(9, 7, px_rgba(40, 50, 60, 255));
    uint8_t *data;
    size_t size;
    char err[256] = "";

    /* sem máscara nem camada gerada: continua na versão 1 */
    CHECK(px_opx_encode(d, &data, &size) && file_version(data) == 1);
    free(data);

    int top = px_doc_add_layer(d, "Título");
    PxLayer *l = &d->layers[top];
    memcpy(px_raster_at(l->pixels, 2, 3), (uint8_t[]){9, 8, 7, 200}, 4);
    CHECK(px_layer_mask_add(d, top, PX_MASK_HIDE_ALL));
    px_mask_make_unique(&l->mask);
    l->mask->data[3 * 9 + 2] = 173;
    l->mask_enabled = false;
    const char *json = "{\"kind\":\"text\",\"text\":\"Ação — olá\\n2ª linha\",\"size\":48}";
    px_layer_set_source(l, json);

    CHECK(px_opx_encode(d, &data, &size) && file_version(data) == 2);
    PxDocument *r = px_opx_decode(data, size, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        CHECK(r->layer_count == 2 && r->layers[0].mask == NULL && r->layers[0].source == NULL);
        CHECK(r->layers[0].mask_enabled && r->layers[0].mask_default == 255);
        const PxLayer *rl = &r->layers[1];
        CHECK(rl->mask && rl->mask->width == 9 && rl->mask->height == 7);
        CHECK(px_mask_get(rl->mask, 2, 3) == 173 && px_mask_get(rl->mask, 0, 0) == 0);
        CHECK(!rl->mask_enabled && rl->mask_default == 0);
        CHECK(rl->source && strcmp(rl->source->text, json) == 0);
        CHECK(memcmp(px_raster_at(rl->pixels, 2, 3), (uint8_t[]){9, 8, 7, 200}, 4) == 0);
        px_doc_free(r);
    }
    /* qualquer truncamento falha sem travar nem vazar um documento pela metade */
    for (size_t cut = 0; cut < size; cut += size / 23 + 1) {
        PxDocument *bad = px_opx_decode(data, cut, err, sizeof err);
        CHECK(bad == NULL);
        px_doc_free(bad);
    }
    /* versão desconhecida é recusada com mensagem própria */
    data[4] = 99;
    CHECK(px_opx_decode(data, size, err, sizeof err) == NULL && strstr(err, "mais nova") != NULL);
    free(data);
    px_doc_free(d);
}

static void test_apx_file_with_mask(void) {
    Editor ed;
    setup(&ed, 12, 12);
    Session *s = editor_session(&ed);
    edit_layer_new(&ed);
    ed.ts.fg = px_rgba(0, 200, 0, 255);
    edit_fill(&ed, false);
    select_rect(&ed, px_rect(3, 3, 6, 6));
    CHECK(edit_layer_mask_add(&ed, PX_MASK_FROM_SELECTION));
    PxRaster *expected = px_composite(s->doc);

    const char *dir = getenv("OPENPIXSTUDIO_TEST_DIR");
    char path[512], err[256] = "";
    snprintf(path, sizeof path, "%s/openpixstudio_máscara_teste.opx", dir ? dir : ".");
    CHECK(px_opx_save(s->doc, path, err, sizeof err));
    PxDocument *r = px_io_open(path, err, sizeof err);
    CHECK(r != NULL);
    if (r) {
        PxRaster *got = px_composite(r);
        CHECK(memcmp(expected->data, got->data, px_raster_bytes(expected)) == 0); /* mesma imagem */
        CHECK(r->layers[1].mask != NULL && r->selection != NULL);
        px_raster_release(got);
        px_doc_free(r);
    }
    CHECK(px_remove_file(path));
    px_raster_release(expected);
    editor_free(&ed);
}

/* ---------------------------------------------------------------------------
 * Mensagens em partes
 * ------------------------------------------------------------------------- */

/* A interface mostra a mensagem no idioma dela a partir do formato e dos
 * argumentos; `status` continua montado, que é o que a linha de comando lê. */
static void test_status_carries_format_and_arguments(void) {
    Editor ed;
    setup(&ed, 8, 4);

    editor_status(&ed, "Aberto: %s (%d × %d px, %d camada)%s%s", "a.png", 1600, 1067, 1, "", "");
    CHECK(strcmp(ed.status, "Aberto: a.png (1600 × 1067 px, 1 camada)") == 0);
    CHECK(strcmp(ed.status_parts.format, "Aberto: %s (%d × %d px, %d camada)%s%s") == 0);
    CHECK(ed.status_parts.count == 6);
    CHECK(strcmp(ed.status_parts.args[0], "a.png") == 0);
    CHECK(strcmp(ed.status_parts.args[1], "1600") == 0);
    CHECK(strcmp(ed.status_parts.args[3], "1") == 0);
    CHECK(ed.status_parts.args[5][0] == 0);

    /* sem argumentos: o formato é a mensagem inteira */
    editor_status(&ed, "A camada está vazia.");
    CHECK(ed.status_parts.count == 0);
    CHECK(strcmp(ed.status_parts.format, ed.status) == 0);

    /* por cento literal não consome argumento */
    editor_status(&ed, "%d%% de %s", 40, "tinta");
    CHECK(strcmp(ed.status, "40% de tinta") == 0);
    CHECK(ed.status_parts.count == 2);
    CHECK(strcmp(ed.status_parts.args[1], "tinta") == 0);

    /* arredondamento: o argumento sai como o formato pede */
    editor_status(&ed, "Use uma largura entre 1 e %.0f pixels.", 300.4);
    CHECK(strcmp(ed.status_parts.args[0], "300") == 0);

    /* especificador fora do suportado: a interface usa o texto montado */
    editor_status(&ed, "%u canais", 3u);
    CHECK(strcmp(ed.status, "3 canais") == 0);
    CHECK(ed.status_parts.count < 0);

    /* o diálogo de mensagem guarda as partes do mesmo jeito */
    editor_message(&ed, "Não foi possível abrir \"%s\".\n\n%s", "a.png", "arquivo truncado");
    CHECK(ed.message_parts.count == 2);
    CHECK(strcmp(ed.message_parts.args[1], "arquivo truncado") == 0);

    editor_free(&ed);
}

int main(void) {
    run_test("seleção: difusão, expandir, contrair, borda e histórico", test_selection_operations);
    run_test("máscara de camada: operações do editor e histórico", test_layer_mask_operations);
    run_test("camadas: mesclar visíveis e rasterizar", test_merge_visible_and_rasterize);
    run_test("projeto .opx v2: máscara e camada gerada", test_apx_layer_extras_roundtrip);
    run_test("projeto .opx v2: arquivo com máscara", test_apx_file_with_mask);
    run_test("mensagens: formato e argumentos para a interface traduzir",
             test_status_carries_format_and_arguments);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
