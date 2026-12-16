/* Private state shared by the ABI adapter and JSON projection, never exposed to Qt. */
#ifndef OPENPIXSTUDIO_BRIDGE_INTERNAL_H
#define OPENPIXSTUDIO_BRIDGE_INTERNAL_H
#include "editor/editor.h"
#include "editor/edit_transform.h"

/* Versão da ABI qx_*: muda junto com ABI_VERSION em ui/native.py. */
#define QX_ABI_VERSION 12
#define QX_THUMB_SIZE 48

#ifdef _WIN32
#define QX_EXPORT __declspec(dllexport)
#else
#define QX_EXPORT __attribute__((visibility("default")))
#endif
/* Declara (para -Wmissing-prototypes) e define uma função exportada. */
#define QX_API(ret, name, args) \
    QX_EXPORT ret name args;    \
    ret name args

typedef struct Bridge {
    Editor ed;
    int dialog;
    PxRaster *composite;
    PxRaster *transform_preview;
    EditPreviewFrame layer_frame; /* prévia de transformação da camada, refeita por área */
    uint32_t session, version;
    /* Quadros da imagem composta (qx_pixels_since): cada recomposição é um quadro novo e
     * guarda a área refeita; um consumidor que conhece o quadro f copia só a união das
     * áreas de f+1 em diante. Antes de frame_reset (troca de documento ou de tamanho) ou
     * mais antigo que o anel, copia tudo. */
    uint32_t frame, frame_reset;
    PxRect frame_area[16];
    float *outline;
    int outline_count;
    uint32_t outline_serial, outline_session, outline_preview;
    unsigned char thumb[QX_THUMB_SIZE * QX_THUMB_SIZE * 4];
    unsigned char curve_lut[256];
    PxMask *range_preview; /* prévia do intervalo de cores (bridge_edit.c) */
    char *json;
    size_t used, capacity;
} Bridge;

/* JSON sempre válido em UTF-8, qualquer que seja o conteúdo do documento. */
const char *bridge_state_json(Bridge *bridge);
const char *bridge_catalog_json(Bridge *bridge);
#endif
