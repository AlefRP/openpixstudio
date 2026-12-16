/*
 * ed_input.h — eventos de entrada no vocabulário do editor.
 *
 * O editor não conhece GLFW: a camada do aplicativo traduz teclas, botões e
 * modificadores da biblioteca de janela para estes códigos.
 */
#ifndef PX_ED_INPUT_H
#define PX_ED_INPUT_H

/* Modificadores (combináveis com |). */
enum {
    ED_MOD_SHIFT = 1 << 0,
    ED_MOD_CTRL = 1 << 1,
    ED_MOD_ALT = 1 << 2,
};

/* Teclas: as imprimíveis usam o próprio código ASCII (letras em maiúscula). */
enum {
    ED_KEY_SPACE = ' ',
    ED_KEY_MINUS = '-',
    ED_KEY_EQUAL = '=',
    ED_KEY_LEFT_BRACKET = '[',
    ED_KEY_RIGHT_BRACKET = ']',
    ED_KEY_ESCAPE = 256,
    ED_KEY_ENTER,
    ED_KEY_TAB,
    ED_KEY_BACKSPACE,
    ED_KEY_DELETE,
    ED_KEY_LEFT,
    ED_KEY_RIGHT,
    ED_KEY_UP,
    ED_KEY_DOWN,
    ED_KEY_F1,
    ED_KEY_KP_ADD,
    ED_KEY_KP_SUBTRACT,
    ED_KEY_KP_ENTER,
};

typedef enum EdButton {
    ED_BUTTON_PRIMARY,
    ED_BUTTON_SECONDARY,
    ED_BUTTON_MIDDLE
} EdButton;

typedef struct PointerEvent {
    float sx, sy; /* na área do documento, em px de tela (origem no canto da área) */
    float x, y;   /* na imagem, em px da imagem (contínuo) */
    EdButton button;
    int mods;
    float pressure; /* caneta: 0..1; mouse: 1 */
} PointerEvent;

#endif
