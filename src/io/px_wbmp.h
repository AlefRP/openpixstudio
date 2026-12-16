/*
 * px_wbmp.h — WBMP (WAP Forum): bitmap de 1 bit, tipo 0 sem compressão.
 * Implementado a partir da especificação pública WBMP [P] e da ficha filtrada
 * knowledge-base/spec/05-codecs-e-formatos.md [E].
 */
#ifndef PX_WBMP_H
#define PX_WBMP_H

#include "core/px_document.h"

/* Lê um WBMP de 1 bit e devolve um documento de uma camada "Fundo" em RGBA8
 * (preto/branco opaco, 72 ppi). */
PxDocument *px_wbmp_load(const char *path, char *err, size_t err_size);

/* Codifica RGBA8 como WBMP de 1 bit (limiar de luminância, 72 ppi); alfa é
 * composto sobre branco. Libere *out com free(). */
bool px_wbmp_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size);

/* .wbmp */
bool px_wbmp_is_path(const char *path);

#endif
