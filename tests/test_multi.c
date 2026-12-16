/* Várias camadas (especificacao/21): escolha, vínculo, alinhar, distribuir, Mover, setas,
 * excluir juntas e o vínculo no .apx versão 5. */
#include "test.h"
#include "editor/edit_multi.h"
#include "editor/edit_ops.h"
#include "io/px_apx.h"

#include <stdlib.h>
#include <string.h>

int g_checks = 0, g_failures = 0;

/* Fundo 64 × 32 e três camadas com um bloco opaco de 4 × 4 em x = 2, 20 e 50. */
static Session *setup(Editor *ed) {
    editor_init(ed, NULL);
    PxDocument *d = px_doc_new(64, 32, px_rgba(255, 255, 255, 255));
    static const int xs[3] = {2, 20, 50};
    static const char *names[3] = {"A", "B", "C"};
    for (int i = 0; i < 3; ++i)
        px_doc_push_layer(d, px_raster_new_filled(4, 4, px_rgba(200, 0, 0, 255)), xs[i], 4 + i * 6, names[i]);
    d->active = 1;
    editor_add_session(ed, d, NULL, "Teste", "Novo");
    ed->prefs.snap = false;
    return editor_session(ed);
}

static void test_pick(void) {
    Editor ed;
    Session *s = setup(&ed);
    int out[8];
    CHECK(edit_picked(s, out, 8) == 1 && out[0] == 1);
    CHECK(edit_layer_pick(&ed, 3, ED_PICK_TOGGLE)); /* entra e vira a ativa */
    CHECK(s->doc->active == 3 && edit_layer_is_picked(s, 1) && edit_layer_is_picked(s, 3));
    CHECK(!edit_layer_is_picked(s, 2));
    CHECK(edit_picked(s, out, 8) == 2 && out[0] == 1 && out[1] == 3);
    CHECK(edit_layer_pick(&ed, 1, ED_PICK_TOGGLE)); /* sai */
    CHECK(!edit_layer_is_picked(s, 1) && s->doc->active == 3);
    CHECK(edit_layer_pick(&ed, 0, ED_PICK_RANGE)); /* da ativa (3) até o fundo */
    CHECK(edit_picked(s, out, 8) == 4 && s->doc->active == 3);
    CHECK(edit_layer_pick(&ed, 3, ED_PICK_TOGGLE)); /* tirar a ativa: outra escolhida assume */
    CHECK(s->doc->active != 3 && !edit_layer_is_picked(s, 3));
    CHECK(edit_layer_pick(&ed, 2, ED_PICK_ONLY));
    CHECK(edit_picked(s, out, 8) == 1 && out[0] == 2 && s->picked_count == 0);
    CHECK(!edit_layer_pick(&ed, 2, ED_PICK_TOGGLE)); /* a única não sai */
    CHECK(!edit_layer_pick(&ed, 9, ED_PICK_ONLY) && !edit_layer_pick(&ed, -1, ED_PICK_ONLY));
    int states = s->history.count;
    edit_layer_select(&ed, 1); /* clique simples limpa a escolha e não entra no histórico */
    CHECK(s->history.count == states && s->doc->active == 1);
    editor_free(&ed);
}

static void test_link_and_move_set(void) {
    Editor ed;
    Session *s = setup(&ed);
    int states = s->history.count;
    CHECK(!edit_layers_link(&ed, true)); /* só uma */
    CHECK(s->history.count == states);
    edit_layer_pick(&ed, 3, ED_PICK_TOGGLE);
    CHECK(edit_layers_link(&ed, true));
    CHECK(s->history.count == states + 1);
    uint32_t link = s->doc->layers[1].link;
    CHECK(link && s->doc->layers[3].link == link && !s->doc->layers[2].link);
    CHECK(!edit_layers_link(&ed, true)); /* já vinculadas */

    /* clique só em A: o conjunto do Mover traz C pelo vínculo */
    edit_layer_select(&ed, 1);
    int set[8];
    int n = edit_move_set(s, set, 8);
    CHECK(n == 2 && set[0] == 1 && set[1] == 3);
    states = s->history.count;
    CHECK(edit_layers_nudge(&ed, 3, -1));
    CHECK(s->history.count == states + 1);
    CHECK(s->doc->layers[1].x == 5 && s->doc->layers[1].y == 3);
    CHECK(s->doc->layers[3].x == 53 && s->doc->layers[3].y == 15);
    CHECK(s->doc->layers[2].x == 20); /* B não anda */

    /* camada bloqueada fica parada */
    s->doc->layers[3].locked = true;
    n = edit_move_set(s, set, 8);
    CHECK(n == 1 && set[0] == 1);
    s->doc->layers[3].locked = false;

    /* Mover arrastando: A e C andam juntos, um estado; desfazer devolve os dois */
    editor_set_tool(&ed, TOOL_MOVE);
    states = s->history.count;
    editor_pointer_press(&ed, 24, 10, ED_BUTTON_PRIMARY, 0);
    editor_pointer_move(&ed, 30, 12, 0, true);
    editor_pointer_release(&ed, 30, 12, ED_BUTTON_PRIMARY, 0);
    CHECK(s->history.count == states + 1);
    CHECK(s->doc->layers[1].x == 11 && s->doc->layers[1].y == 5);
    CHECK(s->doc->layers[3].x == 59 && s->doc->layers[3].y == 17);
    edit_undo(&ed);
    CHECK(s->doc->layers[3].x == 53 && s->doc->layers[1].x == 5);

    /* gesto interrompido (trocar ou fechar documento no meio) devolve as duas e não deixa estado */
    states = s->history.count;
    editor_pointer_press(&ed, 24, 10, ED_BUTTON_PRIMARY, 0);
    editor_pointer_move(&ed, 40, 20, 0, true);
    CHECK(s->doc->layers[3].x == 69 && s->doc->layers[1].x == 21);
    editor_cancel_gesture(&ed);
    editor_pointer_release(&ed, 40, 20, ED_BUTTON_PRIMARY, 0);
    CHECK(s->doc->layers[3].x == 53 && s->doc->layers[3].y == 15);
    CHECK(s->doc->layers[1].x == 5 && s->doc->layers[1].y == 3);
    CHECK(s->history.count == states);

    /* desvincular: com uma só no vínculo, ele some */
    edit_layer_select(&ed, 3);
    CHECK(edit_layers_link(&ed, false));
    CHECK(!s->doc->layers[3].link && !s->doc->layers[1].link);
    edit_undo(&ed);
    CHECK(s->doc->layers[3].link == link && s->doc->layers[1].link == link);
    editor_free(&ed);
}

static void test_align_and_distribute(void) {
    Editor ed;
    Session *s = setup(&ed);
    edit_layer_pick(&ed, 2, ED_PICK_RANGE); /* A (ativa) e B: faixa de 1 a 2 */
    edit_layer_pick(&ed, 3, ED_PICK_TOGGLE);
    int out[8];
    CHECK(edit_picked(s, out, 8) == 3);
    int states = s->history.count;
    CHECK(edit_layers_align(&ed, ED_ALIGN_LEFT));
    CHECK(s->history.count == states + 1);
    CHECK(s->doc->layers[1].x == 2 && s->doc->layers[2].x == 2 && s->doc->layers[3].x == 2);
    CHECK(!edit_layers_align(&ed, ED_ALIGN_LEFT)); /* já alinhadas: nada no histórico */
    CHECK(s->history.count == states + 1);
    edit_undo(&ed);

    CHECK(edit_layers_align(&ed, ED_ALIGN_RIGHT)); /* borda direita de C: 54 */
    CHECK(s->doc->layers[1].x == 50 && s->doc->layers[2].x == 50 && s->doc->layers[3].x == 50);
    edit_undo(&ed);
    CHECK(edit_layers_align(&ed, ED_ALIGN_VCENTER)); /* caixa vertical 4..20 → centros em 12 */
    CHECK(s->doc->layers[1].y == 10 && s->doc->layers[2].y == 10 && s->doc->layers[3].y == 10);
    edit_undo(&ed);

    /* distribuir centros horizontais: 4 e 52 ficam, o do meio vai a 28 (x = 26) */
    CHECK(edit_layers_distribute(&ed, ED_ALIGN_HCENTER));
    CHECK(s->doc->layers[1].x == 2 && s->doc->layers[3].x == 50 && s->doc->layers[2].x == 26);
    CHECK(!edit_layers_distribute(&ed, ED_ALIGN_HCENTER));

    /* menos de três: recusa; bloqueada: recusa sem mudar nada */
    edit_layer_select(&ed, 1);
    edit_layer_pick(&ed, 2, ED_PICK_TOGGLE);
    states = s->history.count;
    CHECK(!edit_layers_distribute(&ed, ED_ALIGN_LEFT));
    s->doc->layers[1].locked = true;
    CHECK(!edit_layers_align(&ed, ED_ALIGN_TOP));
    CHECK(s->history.count == states);
    editor_free(&ed);
}

static void test_delete_picked(void) {
    Editor ed;
    Session *s = setup(&ed);
    edit_layer_pick(&ed, 3, ED_PICK_TOGGLE);
    int states = s->history.count;
    edit_layer_delete(&ed); /* o comando do menu apaga as escolhidas */
    CHECK(s->doc->layer_count == 2 && s->history.count == states + 1);
    CHECK(strcmp(s->doc->layers[1].name, "B") == 0 && s->picked_count == 0); /* A e C saíram */
    edit_undo(&ed);
    CHECK(s->doc->layer_count == 4);

    /* a bloqueada fica e as outras saem */
    edit_layer_select(&ed, 1);
    edit_layer_pick(&ed, 2, ED_PICK_TOGGLE);
    edit_layer_pick(&ed, 3, ED_PICK_TOGGLE);
    s->doc->layers[2].locked = true;
    CHECK(edit_layers_delete(&ed));
    CHECK(s->doc->layer_count == 2 && strcmp(s->doc->layers[1].name, "B") == 0);

    /* nunca fica sem camada */
    edit_layer_select(&ed, 0);
    edit_layer_pick(&ed, 1, ED_PICK_TOGGLE);
    s->doc->layers[1].locked = false;
    CHECK(edit_layers_delete(&ed));
    CHECK(s->doc->layer_count == 1);
    editor_free(&ed);
}

static void test_project_link(void) {
    PxDocument *d = px_doc_new(8, 8, px_rgba(0, 0, 0, 255));
    px_doc_push_layer(d, px_raster_new_filled(2, 2, px_rgba(1, 2, 3, 255)), 1, 1, "L1");
    px_doc_push_layer(d, px_raster_new_filled(2, 2, px_rgba(1, 2, 3, 255)), 3, 3, "L2");
    uint8_t *data = NULL;
    size_t size = 0;
    CHECK(px_apx_encode(d, &data, &size));
    CHECK(size > 8 && data[4] < 5); /* sem vínculo: versão antiga */
    free(data);
    d->layers[1].link = d->layers[2].link = 7;
    CHECK(px_apx_encode(d, &data, &size));
    CHECK(data[4] == 5);
    char err[128] = "";
    PxDocument *back = px_apx_decode(data, size, err, sizeof err);
    CHECK(back && back->layers[1].link == 7 && back->layers[2].link == 7 && back->layers[0].link == 0);
    px_doc_free(back);
    free(data);
    px_doc_free(d);
}

int main(void) {
    test_pick();
    test_link_and_move_set();
    test_align_and_distribute();
    test_delete_picked();
    test_project_link();
    printf("Várias camadas: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
