/*
 * commands.h — registro único de comandos.
 *
 * Cada comando tem rótulo, atalho, regra de habilitação e execução. Os menus e
 * o teclado consultam este registro: nada de texto ou atalho duplicado.
 */
#ifndef PX_COMMANDS_H
#define PX_COMMANDS_H

#include "editor/editor.h"

typedef enum CommandId {
    CMD_NONE,
    /* Arquivo */
    CMD_NEW, CMD_OPEN, CMD_SAVE, CMD_SAVE_AS, CMD_EXPORT, CMD_CLOSE, CMD_QUIT,
    /* Editar */
    CMD_UNDO, CMD_REDO, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_FILL_FG, CMD_FILL_BG, CMD_CLEAR,
    /* Imagem */
    CMD_IMAGE_SIZE, CMD_CANVAS_SIZE, CMD_ROTATE_CW, CMD_ROTATE_CCW, CMD_ROTATE_180,
    CMD_FLIP_H, CMD_FLIP_V, CMD_CROP_SELECTION, CMD_CROP_APPLY, CMD_CROP_CANCEL,
    /* Camada */
    CMD_LAYER_NEW, CMD_LAYER_DUPLICATE, CMD_LAYER_DELETE, CMD_LAYER_RAISE, CMD_LAYER_LOWER,
    CMD_LAYER_MERGE_DOWN, CMD_FLATTEN, CMD_LAYER_FLIP_H, CMD_LAYER_FLIP_V,
    /* Seleção */
    CMD_SELECT_ALL, CMD_DESELECT, CMD_SELECT_INVERT,
    /* Exibir */
    CMD_ZOOM_IN, CMD_ZOOM_OUT, CMD_ZOOM_FIT, CMD_ZOOM_ACTUAL, CMD_TOGGLE_PANELS,
    CMD_THEME_DARK, CMD_THEME_LIGHT,
    /* Ajuda */
    CMD_SHORTCUTS, CMD_ABOUT,
    /* Ajustes e filtros: CMD_EFFECT_FIRST + PxEffectKind */
    CMD_EFFECT_FIRST,
    CMD_COUNT = CMD_EFFECT_FIRST + PX_FX_COUNT
} CommandId;

static inline CommandId command_for_effect(PxEffectKind kind) { return (CommandId)(CMD_EFFECT_FIRST + kind); }

/* Rótulo para menus (ex.: "Salvar como..."), gravado em buf. */
void command_label(CommandId id, char *buf, size_t size);
/* Atalho legível (ex.: "Ctrl+Shift+S"); false se o comando não tem atalho. */
bool command_shortcut(CommandId id, char *buf, size_t size);
bool command_enabled(const Editor *ed, CommandId id);
/* Executa se habilitado e se não houver diálogo aberto ou gesto em andamento. */
bool command_run(Editor *ed, CommandId id);
CommandId command_for_key(int key, int mods);

#endif
