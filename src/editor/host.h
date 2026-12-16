/*
 * host.h — o que o editor pede ao "hospedeiro" (o aplicativo com janela).
 *
 * É a única saída do editor para o mundo exterior: escolher arquivos, abrir
 * caixas de diálogo, encerrar o programa. Nos testes, o hospedeiro é falso.
 * Qualquer função pode ser NULL (o editor trata como "não disponível").
 */
#ifndef PX_HOST_H
#define PX_HOST_H

#include <stdbool.h>
#include <stddef.h>

typedef enum EdDialog {
    ED_DIALOG_NONE,
    ED_DIALOG_NEW,
    ED_DIALOG_IMAGE_SIZE,
    ED_DIALOG_CANVAS_SIZE,
    ED_DIALOG_EFFECT,
    ED_DIALOG_ABOUT,
    ED_DIALOG_SHORTCUTS,
    ED_DIALOG_CONFIRM_CLOSE,
    ED_DIALOG_CONFIRM_QUIT,
    ED_DIALOG_MESSAGE
} EdDialog;

typedef enum EdFileKind {
    ED_FILE_OPEN,
    ED_FILE_SAVE_PROJECT,
    ED_FILE_EXPORT
} EdFileKind;

typedef struct EditorHost {
    void *user;
    /* Caixa "Abrir"/"Salvar como". Devolve false se o usuário cancelar. */
    bool (*choose_file)(void *user, EdFileKind kind, const char *suggested, char *out, size_t out_size);
    void (*show_dialog)(void *user, EdDialog dialog);
    void (*quit)(void *user);
    /* Preferências mudaram (tema, painéis): aplicar e salvar. */
    void (*preferences_changed)(void *user);
} EditorHost;

#endif
