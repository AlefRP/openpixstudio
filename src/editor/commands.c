#include "editor/commands.h"
#include "editor/edit_ops.h"
#include "editor/preview.h"

#include <stdio.h>
#include <string.h>

#define CTRL ED_MOD_CTRL
#define SHIFT ED_MOD_SHIFT
#define ALT ED_MOD_ALT

typedef struct KeyChord {
    int key, mods;
} KeyChord;

typedef struct CommandDef {
    const char *label;
    KeyChord keys[2]; /* o primeiro é o exibido nos menus; key == 0 = sem atalho */
    bool (*enabled)(const Editor *ed);
    void (*run)(Editor *ed);
} CommandDef;

/* ---------------------------------------------------------------------------
 * Regras de habilitação
 * ------------------------------------------------------------------------- */

static const PxDocument *doc(const Editor *ed) {
    const Session *s = editor_session(ed);
    return s ? s->doc : NULL;
}

static bool has_doc(const Editor *ed) { return doc(ed) != NULL; }
static bool can_undo(const Editor *ed) { return has_doc(ed) && px_history_can_undo(&editor_session(ed)->history); }
static bool can_redo(const Editor *ed) { return has_doc(ed) && px_history_can_redo(&editor_session(ed)->history); }
static bool has_clipboard(const Editor *ed) { return ed->clipboard != NULL; }
static bool has_selection(const Editor *ed) { return has_doc(ed) && doc(ed)->selection != NULL; }
static bool has_crop(const Editor *ed) { return has_doc(ed) && ed->crop.active; }
static bool many_layers(const Editor *ed) { return has_doc(ed) && doc(ed)->layer_count > 1; }
static bool can_raise(const Editor *ed) { return has_doc(ed) && doc(ed)->active < doc(ed)->layer_count - 1; }
static bool can_lower(const Editor *ed) { return has_doc(ed) && doc(ed)->active > 0; }

/* ---------------------------------------------------------------------------
 * Execução (funções curtas que adaptam a assinatura)
 * ------------------------------------------------------------------------- */

static void run_new(Editor *ed) { editor_host_dialog(ed, ED_DIALOG_NEW); }
static void run_open(Editor *ed) { editor_open_dialog(ed); }
static void run_save(Editor *ed) { editor_save(ed, false); }
static void run_save_as(Editor *ed) { editor_save(ed, true); }
static void run_close(Editor *ed) { editor_close(ed, ed->active, false); }
static void run_cut(Editor *ed) { edit_copy(ed, true); }
static void run_copy(Editor *ed) { edit_copy(ed, false); }
static void run_fill_fg(Editor *ed) { edit_fill(ed, false); }
static void run_fill_bg(Editor *ed) { edit_fill(ed, true); }
static void run_image_size(Editor *ed) { editor_host_dialog(ed, ED_DIALOG_IMAGE_SIZE); }
static void run_canvas_size(Editor *ed) { editor_host_dialog(ed, ED_DIALOG_CANVAS_SIZE); }
static void run_rotate_cw(Editor *ed) { edit_rotate(ed, 1); }
static void run_rotate_ccw(Editor *ed) { edit_rotate(ed, 3); }
static void run_rotate_180(Editor *ed) { edit_rotate(ed, 2); }
static void run_flip_h(Editor *ed) { edit_flip(ed, true); }
static void run_flip_v(Editor *ed) { edit_flip(ed, false); }
static void run_layer_flip_h(Editor *ed) { edit_layer_flip(ed, true); }
static void run_layer_flip_v(Editor *ed) { edit_layer_flip(ed, false); }
static void run_zoom_in(Editor *ed) { edit_zoom(ed, 1); }
static void run_zoom_out(Editor *ed) { edit_zoom(ed, -1); }
static void run_shortcuts(Editor *ed) { editor_host_dialog(ed, ED_DIALOG_SHORTCUTS); }
static void run_about(Editor *ed) { editor_host_dialog(ed, ED_DIALOG_ABOUT); }

static void run_toggle_panels(Editor *ed) {
    ed->prefs.show_panels = !ed->prefs.show_panels;
    editor_host_preferences_changed(ed);
}

static void set_theme(Editor *ed, Theme theme) {
    ed->prefs.theme = theme;
    editor_host_preferences_changed(ed);
}
static void run_theme_dark(Editor *ed) { set_theme(ed, THEME_DARK); }
static void run_theme_light(Editor *ed) { set_theme(ed, THEME_LIGHT); }

static void run_quit(Editor *ed) {
    if (editor_modified_count(ed) > 0) editor_host_dialog(ed, ED_DIALOG_CONFIRM_QUIT);
    else editor_host_quit(ed);
}

/* ---------------------------------------------------------------------------
 * Tabela
 * ------------------------------------------------------------------------- */

static const CommandDef k_commands[CMD_EFFECT_FIRST] = {
    [CMD_NEW] = {"Novo...", {{'N', CTRL}}, NULL, run_new},
    [CMD_OPEN] = {"Abrir...", {{'O', CTRL}}, NULL, run_open},
    [CMD_SAVE] = {"Salvar", {{'S', CTRL}}, has_doc, run_save},
    [CMD_SAVE_AS] = {"Salvar como...", {{'S', CTRL | SHIFT}}, has_doc, run_save_as},
    [CMD_EXPORT] = {"Exportar como imagem...", {{'E', CTRL | ALT}}, has_doc, editor_export},
    [CMD_CLOSE] = {"Fechar", {{'W', CTRL}}, has_doc, run_close},
    [CMD_QUIT] = {"Sair", {{'Q', CTRL}}, NULL, run_quit},

    [CMD_UNDO] = {"Desfazer", {{'Z', CTRL}}, can_undo, edit_undo},
    [CMD_REDO] = {"Refazer", {{'Z', CTRL | SHIFT}, {'Y', CTRL}}, can_redo, edit_redo},
    [CMD_CUT] = {"Recortar", {{'X', CTRL}}, has_doc, run_cut},
    [CMD_COPY] = {"Copiar", {{'C', CTRL}}, has_doc, run_copy},
    [CMD_PASTE] = {"Colar", {{'V', CTRL}}, has_clipboard, edit_paste},
    [CMD_FILL_FG] = {"Preencher com a cor da frente", {{ED_KEY_BACKSPACE, ALT}}, has_doc, run_fill_fg},
    [CMD_FILL_BG] = {"Preencher com a cor de fundo", {{ED_KEY_BACKSPACE, CTRL}}, has_doc, run_fill_bg},
    [CMD_CLEAR] = {"Apagar seleção", {{ED_KEY_DELETE, 0}}, has_doc, edit_clear},

    [CMD_IMAGE_SIZE] = {"Tamanho da imagem...", {{'I', CTRL | ALT}}, has_doc, run_image_size},
    [CMD_CANVAS_SIZE] = {"Tamanho da tela...", {{'C', CTRL | ALT}}, has_doc, run_canvas_size},
    [CMD_ROTATE_CW] = {"Girar 90° horário", {{0, 0}}, has_doc, run_rotate_cw},
    [CMD_ROTATE_CCW] = {"Girar 90° anti-horário", {{0, 0}}, has_doc, run_rotate_ccw},
    [CMD_ROTATE_180] = {"Girar 180°", {{0, 0}}, has_doc, run_rotate_180},
    [CMD_FLIP_H] = {"Espelhar horizontal", {{0, 0}}, has_doc, run_flip_h},
    [CMD_FLIP_V] = {"Espelhar vertical", {{0, 0}}, has_doc, run_flip_v},
    [CMD_CROP_SELECTION] = {"Cortar para a seleção", {{0, 0}}, has_selection, edit_crop_to_selection},
    [CMD_CROP_APPLY] = {"Aplicar corte", {{ED_KEY_ENTER, 0}, {ED_KEY_KP_ENTER, 0}}, has_crop, edit_crop_apply},
    [CMD_CROP_CANCEL] = {"Cancelar corte", {{ED_KEY_ESCAPE, 0}}, has_crop, edit_crop_cancel},

    [CMD_LAYER_NEW] = {"Nova camada", {{'N', CTRL | SHIFT}}, has_doc, edit_layer_new},
    [CMD_LAYER_DUPLICATE] = {"Duplicar camada", {{'J', CTRL}}, has_doc, edit_layer_duplicate},
    [CMD_LAYER_DELETE] = {"Excluir camada", {{0, 0}}, many_layers, edit_layer_delete},
    [CMD_LAYER_RAISE] = {"Subir camada", {{ED_KEY_RIGHT_BRACKET, CTRL}}, can_raise, edit_layer_raise},
    [CMD_LAYER_LOWER] = {"Descer camada", {{ED_KEY_LEFT_BRACKET, CTRL}}, can_lower, edit_layer_lower},
    [CMD_LAYER_MERGE_DOWN] = {"Mesclar abaixo", {{'E', CTRL}}, can_lower, edit_layer_merge_down},
    [CMD_FLATTEN] = {"Achatar imagem", {{0, 0}}, has_doc, edit_flatten},
    [CMD_LAYER_FLIP_H] = {"Espelhar camada horizontal", {{0, 0}}, has_doc, run_layer_flip_h},
    [CMD_LAYER_FLIP_V] = {"Espelhar camada vertical", {{0, 0}}, has_doc, run_layer_flip_v},

    [CMD_SELECT_ALL] = {"Tudo", {{'A', CTRL}}, has_doc, edit_select_all},
    [CMD_DESELECT] = {"Desmarcar", {{'D', CTRL}}, has_selection, edit_deselect},
    [CMD_SELECT_INVERT] = {"Inverter", {{'I', CTRL | SHIFT}}, has_doc, edit_invert_selection},

    [CMD_ZOOM_IN] = {"Aproximar", {{ED_KEY_EQUAL, CTRL}, {ED_KEY_KP_ADD, CTRL}}, has_doc, run_zoom_in},
    [CMD_ZOOM_OUT] = {"Afastar", {{ED_KEY_MINUS, CTRL}, {ED_KEY_KP_SUBTRACT, CTRL}}, has_doc, run_zoom_out},
    [CMD_ZOOM_FIT] = {"Ajustar à janela", {{'0', CTRL}}, has_doc, edit_zoom_fit},
    [CMD_ZOOM_ACTUAL] = {"Tamanho real (100%)", {{'1', CTRL}}, has_doc, edit_zoom_actual},
    [CMD_TOGGLE_PANELS] = {"Mostrar/ocultar painéis", {{ED_KEY_TAB, 0}}, NULL, run_toggle_panels},
    [CMD_THEME_DARK] = {"Tema escuro", {{0, 0}}, NULL, run_theme_dark},
    [CMD_THEME_LIGHT] = {"Tema claro", {{0, 0}}, NULL, run_theme_light},

    [CMD_SHORTCUTS] = {"Atalhos de teclado", {{ED_KEY_F1, 0}}, NULL, run_shortcuts},
    [CMD_ABOUT] = {"Sobre o " PX_APP_NAME, {{0, 0}}, NULL, run_about},
};

/* Atalhos dos ajustes (os demais efeitos ficam só no menu). */
static KeyChord effect_shortcut(PxEffectKind kind) {
    switch (kind) {
    case PX_FX_INVERT: return (KeyChord){'I', CTRL};
    case PX_FX_DESATURATE: return (KeyChord){'U', CTRL | SHIFT};
    case PX_FX_LEVELS: return (KeyChord){'L', CTRL};
    case PX_FX_HUE_SATURATION: return (KeyChord){'U', CTRL};
    case PX_FX_CURVES: return (KeyChord){'M', CTRL};
    default: return (KeyChord){0, 0};
    }
}

static bool is_effect(CommandId id) { return id >= CMD_EFFECT_FIRST && id < CMD_COUNT; }
static PxEffectKind effect_of(CommandId id) { return (PxEffectKind)(id - CMD_EFFECT_FIRST); }

static void run_effect(Editor *ed, PxEffectKind kind) {
    if (!px_effect_has_params(kind)) edit_apply_effect(ed, kind);
    else if (preview_begin(ed, kind)) editor_host_dialog(ed, ED_DIALOG_EFFECT);
}

/* ---------------------------------------------------------------------------
 * API
 * ------------------------------------------------------------------------- */

void command_label(CommandId id, char *buf, size_t size) {
    if (is_effect(id)) {
        PxEffectKind k = effect_of(id);
        snprintf(buf, size, "%s%s", px_effect_name(k), px_effect_has_params(k) ? "..." : "");
    } else if (id > CMD_NONE && id < CMD_EFFECT_FIRST && k_commands[id].label) {
        snprintf(buf, size, "%s", k_commands[id].label);
    } else {
        snprintf(buf, size, "?");
    }
}

static const char *key_name(int key, char *tmp) {
    switch (key) {
    case ED_KEY_ESCAPE: return "Esc";
    case ED_KEY_ENTER: return "Enter";
    case ED_KEY_TAB: return "Tab";
    case ED_KEY_BACKSPACE: return "Backspace";
    case ED_KEY_DELETE: return "Delete";
    case ED_KEY_F1: return "F1";
    default:
        tmp[0] = (char)key;
        tmp[1] = '\0';
        return tmp;
    }
}

bool command_shortcut(CommandId id, char *buf, size_t size) {
    KeyChord k = is_effect(id) ? effect_shortcut(effect_of(id))
                               : (id > CMD_NONE && id < CMD_EFFECT_FIRST ? k_commands[id].keys[0] : (KeyChord){0, 0});
    if (!k.key) return false;
    char tmp[2];
    snprintf(buf, size, "%s%s%s%s", (k.mods & CTRL) ? "Ctrl+" : "", (k.mods & SHIFT) ? "Shift+" : "",
             (k.mods & ALT) ? "Alt+" : "", key_name(k.key, tmp));
    return true;
}

bool command_enabled(const Editor *ed, CommandId id) {
    if (is_effect(id)) return has_doc(ed);
    if (id <= CMD_NONE || id >= CMD_EFFECT_FIRST || !k_commands[id].run) return false;
    return !k_commands[id].enabled || k_commands[id].enabled(ed);
}

bool command_run(Editor *ed, CommandId id) {
    if (ed->modal || ed->dragging) return false;
    /* Delete vira atalho do menu antes de chegar à tela: a ferramenta que usa a tecla (ponto da
     * forma, vértice da caneta) tem a vez antes de apagar a seleção. */
    if (id == CMD_CLEAR && editor_tool_key(ed, ED_KEY_DELETE, 0)) return true;
    if (!command_enabled(ed, id)) return false;
    if (is_effect(id)) run_effect(ed, effect_of(id));
    else k_commands[id].run(ed);
    return true;
}

CommandId command_for_key(int key, int mods) {
    if (!key) return CMD_NONE;
    for (int id = CMD_NONE + 1; id < CMD_EFFECT_FIRST; ++id)
        for (int k = 0; k < 2; ++k)
            if (k_commands[id].keys[k].key == key && k_commands[id].keys[k].mods == mods) return (CommandId)id;
    for (int kind = 0; kind < PX_FX_COUNT; ++kind) {
        KeyChord c = effect_shortcut((PxEffectKind)kind);
        if (c.key == key && c.mods == mods) return command_for_effect((PxEffectKind)kind);
    }
    return CMD_NONE;
}
