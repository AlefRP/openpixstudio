/*
 * px_pcx.h — PCX (ZSoft): leitura de 1/2/4/8 bits indexados, planar 2–4
 * planos e 24 bits RGB; gravação em 24 bits, versão 5, RLE.
 * Implementado a partir da especificação pública PCX [P] e da ficha filtrada
 * knowledge-base/spec/05-codecs-e-formatos.md [E].
 */
#ifndef PX_PCX_H
#define PX_PCX_H

#include "core/px_document.h"

/* Lê um PCX e devolve um documento de uma camada "Fundo" em RGBA8. */
PxDocument *px_pcx_load(const char *path, char *err, size_t err_size);

/* Codifica RGBA8 como PCX versão 5, 3 planos de 8 bits (RGB), RLE; alfa é
 * composto sobre branco. Libere *out com free(). */
bool px_pcx_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size);

/* .pcx */
bool px_pcx_is_path(const char *path);

#endif
