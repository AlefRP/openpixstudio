/*
 * px_pxr.h — Pixar (PXR): leitura de 8 e 16 bits, tiles com despejo (dumped) ou
 * RLE por pacotes; gravação em 8 bits RGB, um tile, sem compressão.
 * Implementado a partir da especificação pública Pixar Image Computer ("The
 * Format of Stored Pictures") [P] e da ficha filtrada 05 [E].
 */
#ifndef PX_PXR_H
#define PX_PXR_H

#include "core/px_document.h"
#include "core/px_icc.h"

/*
 * Lê um Pixar (.pxr) e devolve um documento de uma camada "Fundo" em RGBA8.
 * Amostras de 16 bits viram 8 com deslocamento de 3 bits e saturação; nesse
 * caso color->depth_reduced avisa (color pode ser NULL).
 */
PxDocument *px_pxr_load(const char *path, PxColorReport *color, char *err, size_t err_size);

/*
 * Codifica RGBA8 como Pixar de 8 bits RGB (máscara R|G|B), um único tile igual
 * à imagem, sem compressão, com o arquivo completado com zeros até múltiplo de
 * 0x400; alfa é composto sobre branco. Libere *out com free().
 */
bool px_pxr_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size);

/* .pxr */
bool px_pxr_is_path(const char *path);

#endif
