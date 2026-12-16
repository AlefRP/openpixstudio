/*
 * test_editor.c — a camada do editor testada sem janela: um hospedeiro falso
 * registra o que o editor pede, e os gestos do mouse são simulados.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "editor/commands.h"
#include "editor/edit_ops.h"
#include "editor/editor.h"
#include "editor/editor_settings.h"
#include "editor/preview.h"
#include "io/px_file.h"

typedef struct FakeHost {
    EdDialog last_dialog;
    int dialogs;
    bool quit;
    int prefs_changed;
} FakeHost;

static void fake_dialog(void *user, EdDialog d) {
    FakeHost *h = user;
    h->last_dialog = d;
    h->dialogs++;
}
static void fake_quit(void *user) { ((FakeHost *)user)->quit = true; }
static void fake_prefs(void *user) { ((FakeHost *)user)->prefs_changed++; }

static void setup(Editor *ed, FakeHost *host, int w, int h) {
    memset(host, 0, sizeof *host);
    EditorHost eh = {host, NULL, fake_dialog, fake_quit, fake_prefs};
    editor_init(ed, &eh);
    ed->prefs.snap = false; /* estes testes medem a geometria das ferramentas; o encaixe tem teste próprio */
    editor_set_viewport(ed, (float)w, (float)h); /* área = imagem, zoom 1 */
    editor_new_document(ed, w, h, px_rgba(255, 255, 255, 255), 72);
    Session *s = editor_session(ed);
    s->view.zoom = 1.0f;
    s->view.pan_x = s->view.pan_y = 0.0f;
    s->fit_pending = false;
}

/* Gesto completo: pressiona em (x0, y0), arrasta em passos até (x1, y1), solta. */
static void gesture(Editor *ed, float x0, float y0, float x1, float y1, int mods) {
    editor_pointer_press(ed, x0, y0, ED_BUTTON_PRIMARY, mods);
    for (int i = 1; i <= 8; ++i) {
        float t = (float)i / 8.0f;
        editor_pointer_move(ed, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, mods, true);
    }
    editor_pointer_release(ed, x1, y1, ED_BUTTON_PRIMARY, mods);
}

static const uint8_t *px_at(Editor *ed, int layer, int x, int y) {
    const PxLayer *l = &editor_session(ed)->doc->layers[layer];
    return px_raster_at(l->pixels, x - l->x, y - l->y);
}

static void test_view_math(void) {
    View v = {1, 0, 0};
    view_fit(&v, 1000, 600, 2000, 1000, 0, false);
    CHECK_NEAR(v.zoom, 0.5, 1e-6);
    CHECK_NEAR(v.pan_y, 50, 1e-6);
    float x, y;
    view_to_image(&v, 300, 200, &x, &y);
    view_set_zoom(&v, 2.0f, 300, 200);
    float x2, y2;
    view_to_image(&v, 300, 200, &x2, &y2);
    CHECK_NEAR(x, x2, 0.6);
    CHECK_NEAR(y, y2, 0.6);
    view_zoom_step(&v, 1, 0, 0);
    CHECK_NEAR(v.zoom, 3.0, 1e-6);
}

static void test_paint_undo(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 40, 30);
    editor_set_tool(&ed, TOOL_BRUSH);
    ed.ts.brush.size = 5;
    gesture(&ed, 5.5f, 10.5f, 30.5f, 10.5f, 0);
    Session *s = editor_session(&ed);
    CHECK(s->history.count == 2 && strcmp(s->history.entries[1].label, "Pincel") == 0);
    CHECK(px_at(&ed, 0, 20, 10)[0] < 50);
    CHECK(session_is_modified(s));
    CHECK(editor_key(&ed, 'Z', ED_MOD_CTRL)); /* desfazer pelo atalho */
    CHECK(px_at(&ed, 0, 20, 10)[0] == 255);
    CHECK(command_run(&ed, CMD_REDO));
    CHECK(px_at(&ed, 0, 20, 10)[0] < 50);
    editor_free(&ed);
}

static void test_selection_tools(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 50, 50);
    editor_set_tool(&ed, TOOL_MARQUEE_RECT);
    gesture(&ed, 10, 10, 30, 20, 0);
    PxRect b;
    CHECK(px_doc_selection_bounds(editor_session(&ed)->doc, &b) && b.x == 10 && b.w == 20 && b.h == 10);
    /* clique simples desmarca */
    editor_pointer_press(&ed, 40, 40, ED_BUTTON_PRIMARY, 0);
    editor_pointer_release(&ed, 40, 40, ED_BUTTON_PRIMARY, 0);
    CHECK(editor_session(&ed)->doc->selection == NULL);

    /* laço com Shift adiciona */
    editor_set_tool(&ed, TOOL_LASSO);
    editor_pointer_press(&ed, 5, 5, ED_BUTTON_PRIMARY, ED_MOD_SHIFT);
    editor_pointer_move(&ed, 25, 5, ED_MOD_SHIFT, true);
    editor_pointer_move(&ed, 25, 25, ED_MOD_SHIFT, true);
    editor_pointer_move(&ed, 5, 25, ED_MOD_SHIFT, true);
    editor_pointer_release(&ed, 5, 25, ED_BUTTON_PRIMARY, ED_MOD_SHIFT);
    CHECK(px_doc_selection_bounds(editor_session(&ed)->doc, &b) && b.w >= 19 && b.h >= 19);
    CHECK(strcmp(editor_session(&ed)->history.entries[editor_session(&ed)->history.current].label, "Laço") == 0);

    /* varinha: o documento é todo branco → seleciona tudo */
    editor_set_tool(&ed, TOOL_MAGIC_WAND);
    editor_pointer_press(&ed, 1, 1, ED_BUTTON_PRIMARY, 0);
    CHECK(!ed.dragging);
    CHECK(px_doc_selection_bounds(editor_session(&ed)->doc, &b) && b.w == 50 && b.h == 50);
    editor_free(&ed);
}

static void test_move_crop_bucket(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 20, 20);
    edit_layer_new(&ed);
    editor_set_tool(&ed, TOOL_BUCKET);
    editor_pointer_press(&ed, 5, 5, ED_BUTTON_PRIMARY, 0); /* camada nova transparente: preenche tudo */
    CHECK(px_at(&ed, 1, 5, 5)[3] == 255 && px_at(&ed, 1, 5, 5)[0] == 0);

    editor_set_tool(&ed, TOOL_MOVE);
    gesture(&ed, 5, 5, 8, 9, 0);
    const PxLayer *l = px_doc_active_layer(editor_session(&ed)->doc);
    CHECK(l->x == 3 && l->y == 4);

    editor_set_tool(&ed, TOOL_CROP);
    gesture(&ed, 2, 2, 12, 10, 0);
    CHECK(ed.crop.active && ed.crop.rect.w == 10 && ed.crop.rect.h == 8);
    CHECK(editor_key(&ed, ED_KEY_ENTER, 0));
    CHECK(!ed.crop.active && editor_session(&ed)->doc->width == 10 && editor_session(&ed)->doc->height == 8);
    editor_free(&ed);
}

static void test_keys_and_commands(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 10, 10);
    editor_key(&ed, 'M', 0);
    CHECK(ed.tool == TOOL_MARQUEE_RECT);
    editor_key(&ed, 'M', 0);
    CHECK(ed.tool == TOOL_MARQUEE_ELLIPSE); /* repetir a tecla alterna no grupo */
    editor_key(&ed, 'X', 0);
    CHECK(ed.ts.fg.r == 255 && ed.ts.bg.r == 0);

    CHECK(!command_enabled(&ed, CMD_LAYER_DELETE)); /* uma camada só */
    CHECK(command_run(&ed, CMD_LAYER_NEW));
    CHECK(command_enabled(&ed, CMD_LAYER_DELETE) && editor_session(&ed)->doc->layer_count == 2);
    CHECK(command_for_key('N', ED_MOD_CTRL | ED_MOD_SHIFT) == CMD_LAYER_NEW);
    CHECK(command_for_key('Y', ED_MOD_CTRL) == CMD_REDO);
    char buf[64];
    CHECK(command_shortcut(CMD_SAVE_AS, buf, sizeof buf) && strcmp(buf, "Ctrl+Shift+S") == 0);
    CHECK(!command_shortcut(CMD_FLATTEN, buf, sizeof buf));
    command_label(command_for_effect(PX_FX_GAUSSIAN_BLUR), buf, sizeof buf);
    CHECK(strcmp(buf, "Desfoque gaussiano...") == 0);

    CHECK(command_run(&ed, CMD_NEW) && host.last_dialog == ED_DIALOG_NEW);
    ed.modal = true; /* com diálogo aberto, nada roda */
    CHECK(!command_run(&ed, CMD_LAYER_NEW));
    ed.modal = false;

    CHECK(command_run(&ed, CMD_THEME_LIGHT) && ed.prefs.theme == THEME_LIGHT && host.prefs_changed == 1);

    /* fechar documento modificado pede confirmação; sair também */
    CHECK(!editor_close(&ed, 0, false) && host.last_dialog == ED_DIALOG_CONFIRM_CLOSE);
    command_run(&ed, CMD_QUIT);
    CHECK(host.last_dialog == ED_DIALOG_CONFIRM_QUIT && !host.quit);
    CHECK(editor_close(&ed, 0, true) && editor_session(&ed) == NULL);
    command_run(&ed, CMD_QUIT);
    CHECK(host.quit);
    editor_free(&ed);
}

static void test_effect_preview(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 8, 8);
    Session *s = editor_session(&ed);
    int states = s->history.count;
    /* o comando de um efeito com parâmetros abre o diálogo e inicia a prévia */
    CHECK(command_run(&ed, command_for_effect(PX_FX_POSTERIZE)) && host.last_dialog == ED_DIALOG_EFFECT);
    CHECK(ed.preview.active);
    preview_cancel(&ed);
    CHECK(!ed.preview.active && s->history.count == states);

    CHECK(preview_begin(&ed, PX_FX_BRIGHTNESS_CONTRAST));
    px_effect_set(&ed.preview.fx, "brightness", -150);
    preview_update(&ed);
    uint8_t dark = px_at(&ed, 0, 3, 3)[0];
    ed.preview.enabled = false;
    preview_update(&ed);
    CHECK(px_at(&ed, 0, 3, 3)[0] != dark); /* sem prévia, volta ao original */
    ed.preview.enabled = true;
    preview_commit(&ed);
    CHECK(s->history.count == states + 1 && px_at(&ed, 0, 3, 3)[0] == dark);
    CHECK(px_effect_get(&ed.last_fx[PX_FX_BRIGHTNESS_CONTRAST], "brightness") == -150); /* lembra os últimos parâmetros */

    CHECK(preview_begin(&ed, PX_FX_GAUSSIAN_BLUR));
    preview_update(&ed);
    preview_cancel(&ed);
    CHECK(s->history.count == states + 1 && px_at(&ed, 0, 3, 3)[0] == dark);
    editor_free(&ed);
}

static void test_opacity_pending(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 4, 4);
    Session *s = editor_session(&ed);
    edit_layer_set_opacity(&ed, 0, 0.5f);
    edit_layer_set_opacity(&ed, 0, 0.4f); /* arrastando: ainda sem estado novo */
    CHECK(s->history.count == 1 && ed.pending_label != NULL);
    editor_flush_pending(&ed);
    CHECK(s->history.count == 2 && ed.pending_label == NULL);
    editor_free(&ed);
}

/* Salvar e abrir por caminho: falha não muda o documento, o caminho nem o estado "modificado". */
static void test_save_paths(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 12, 10);
    Session *s = editor_session(&ed);
    edit_layer_new(&ed);
    CHECK(session_is_modified(s) && s->path[0] == '\0');

    const char *dir = getenv("OPENPIXSTUDIO_TEST_DIR");
    char path[512], missing[512], legacy[512];
    snprintf(path, sizeof path, "%s/openpixstudio_editor_salvar.opx", dir ? dir : ".");
    snprintf(missing, sizeof missing, "%s/pasta_que_nao_existe/x.opx", dir ? dir : ".");
    snprintf(legacy, sizeof legacy, "%s/openpixstudio_editor_antigo.phx", dir ? dir : ".");

    int dialogs = host.dialogs;
    CHECK(!editor_save_path(&ed, missing));
    CHECK(host.dialogs == dialogs + 1 && host.last_dialog == ED_DIALOG_MESSAGE);
    CHECK(session_is_modified(s) && s->path[0] == '\0');

    char too_long[SESSION_PATH_MAX + 64];
    memset(too_long, 'a', sizeof too_long - 1);
    too_long[sizeof too_long - 1] = '\0';
    CHECK(!editor_save_path(&ed, too_long) && !editor_open_path(&ed, too_long) && !editor_open_path(&ed, ""));
    CHECK(s->path[0] == '\0' && ed.session_count == 1);

    CHECK(editor_save_path(&ed, path));
    CHECK(!session_is_modified(s) && strcmp(s->path, path) == 0 && strcmp(s->name, "openpixstudio_editor_salvar.opx") == 0);
    edit_layer_new(&ed);
    CHECK(session_is_modified(s) && editor_save(&ed, false) && !session_is_modified(s)); /* mesmo caminho, sem diálogo */

    /* projeto com a extensão antiga: abre, mas sem caminho — salvar vai pedir um .opx novo */
    size_t size = 0;
    uint8_t *bytes = px_read_file(path, &size);
    CHECK(bytes != NULL && px_write_file(legacy, bytes, size));
    free(bytes);
    CHECK(editor_open_path(&ed, legacy) && ed.session_count == 2);
    CHECK(editor_session(&ed)->path[0] == '\0' && editor_session(&ed)->doc->layer_count == 3);
    CHECK(!editor_save(&ed, false)); /* hospedeiro de teste não escolhe arquivo: nada é gravado por cima */

    CHECK(px_remove_file(path) && px_remove_file(legacy));
    editor_free(&ed);
}

/* A tabela de opções: cada opção aceita o valor, respeita a faixa e é lida de volta. */
static void test_setting_table(void) {
    Editor ed;
    FakeHost host;
    setup(&ed, &host, 40, 30);
    int count = 0;
    const EdSettingInfo *table = ed_settings(&count);
    CHECK(count > 30);
    editor_set_tool(&ed, TOOL_BRUSH);
    for (int i = 0; i < count; ++i) {
        const EdSettingInfo *s = &table[i];
        CHECK(ed_setting_find(s->name) == s);
        float high = s->max;
        if (s->variant == ED_SETTING_TIP) high = (float)ed.tip_count;
        if (s->variant == ED_SETTING_PATTERN) high = (float)px_maxi(0, ed.pattern_count - 1);
        if (s->kind == ED_SETTING_BOOL) { /* diferente de zero liga; não há faixa a respeitar */
            CHECK(ed_setting_set(&ed, s->name, 0) && ed_setting_get(&ed, s) == 0.0f);
            CHECK(ed_setting_set(&ed, s->name, 1) && ed_setting_get(&ed, s) == 1.0f);
            continue;
        }
        CHECK(ed_setting_set(&ed, s->name, s->min - 1.0f));
        CHECK_NEAR(ed_setting_get(&ed, s), s->min, 1e-6);
        CHECK(ed_setting_set(&ed, s->name, high + 1.0f));
        CHECK_NEAR(ed_setting_get(&ed, s), high, 1e-6);
    }
    /* tolerância: a borracha de fundo tem a sua; a varinha e o balde compartilham */
    const EdSettingInfo *tolerance = ed_setting_find("tolerance");
    editor_set_tool(&ed, TOOL_MAGIC_WAND);
    CHECK(ed_setting_set(&ed, "tolerance", 50));
    editor_set_tool(&ed, TOOL_BUCKET);
    CHECK_NEAR(ed_setting_get(&ed, tolerance), 50, 1e-6);
    editor_set_tool(&ed, TOOL_BG_ERASER);
    CHECK(ed_setting_set(&ed, "tolerance", 80));
    CHECK_NEAR(ed_setting_get(&ed, tolerance), 80, 1e-6);
    editor_set_tool(&ed, TOOL_MAGIC_WAND);
    CHECK_NEAR(ed_setting_get(&ed, tolerance), 50, 1e-6);
    /* todas as camadas: conta-gotas, balde e varinha compartilham; a seleção rápida tem a sua */
    const EdSettingInfo *all_layers = ed_setting_find("all_layers");
    editor_set_tool(&ed, TOOL_EYEDROPPER);
    CHECK(ed_setting_set(&ed, "all_layers", 1));
    editor_set_tool(&ed, TOOL_QUICK_SELECT);
    CHECK_NEAR(ed_setting_get(&ed, all_layers), 0, 1e-6);
    editor_set_tool(&ed, TOOL_BUCKET);
    CHECK_NEAR(ed_setting_get(&ed, all_layers), 1, 1e-6);
    /* opacidade do preenchimento: degradê e balde andam juntos; a borracha mágica tem a sua */
    const EdSettingInfo *fill_opacity = ed_setting_find("fill_opacity");
    editor_set_tool(&ed, TOOL_GRADIENT);
    CHECK(ed_setting_set(&ed, "fill_opacity", 0.5f));
    editor_set_tool(&ed, TOOL_BUCKET);
    CHECK_NEAR(ed_setting_get(&ed, fill_opacity), 0.5, 1e-6);
    editor_set_tool(&ed, TOOL_MAGIC_ERASER);
    CHECK(ed_setting_set(&ed, "fill_opacity", 0.25f));
    editor_set_tool(&ed, TOOL_BUCKET);
    CHECK_NEAR(ed_setting_get(&ed, fill_opacity), 0.5, 1e-6);
    /* pincel: ferramenta que não pinta recusa a gravação, e o estado mostra o pincel padrão */
    editor_set_tool(&ed, TOOL_MOVE);
    ed.ts.brush.size = 12;
    CHECK(!ed_setting_set(&ed, "size", 40));
    CHECK_NEAR(ed_setting_get(&ed, ed_setting_find("size")), 12, 1e-6);
    /* nome desconhecido, valor não finito e preferência */
    CHECK(!ed_setting_set(&ed, "nao_existe", 1));
    CHECK(!ed_setting_set(&ed, "size", NAN));
    CHECK(ed_setting_set(&ed, "grid_step", 5000) && ed.prefs.grid_step == 4096);
    CHECK(!ed_setting_find("nao_existe") && ed_setting_find(NULL) == NULL);
    editor_free(&ed);
}

void run_editor_tests(void) {
    run_test("editor: tabela de opções", test_setting_table);
    run_test("editor: matemática da vista", test_view_math);
    run_test("editor: pincel, desfazer e refazer", test_paint_undo);
    run_test("editor: letreiro, laço e varinha", test_selection_tools);
    run_test("editor: balde, mover e corte", test_move_crop_bucket);
    run_test("editor: teclas e comandos", test_keys_and_commands);
    run_test("editor: prévia de ajustes", test_effect_preview);
    run_test("editor: opacidade gravada ao soltar", test_opacity_pending);
    run_test("editor: salvar e abrir por caminho", test_save_paths);
}
