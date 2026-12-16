/*
 * px_apx.h — formato de projeto do Alpha Pix (.apx).
 * Projetos antigos (.phx, assinatura "PHX1") são lidos; a gravação é sempre .apx.
 * Especificação: especificacao/09-formatos-de-arquivo.md.
 */
#ifndef PX_APX_H
#define PX_APX_H

#include "core/px_document.h"

#define PX_PROJECT_EXT ".apx"
#define PX_LEGACY_PROJECT_EXT ".phx"

/* Serialização em memória (testável sem disco). *data deve ser liberado com free(). */
bool px_apx_encode(const PxDocument *d, uint8_t **data, size_t *size);
PxDocument *px_apx_decode(const uint8_t *data, size_t size, char *err, size_t err_size);

/* Atalhos que leem/gravam o arquivo. */
PxDocument *px_apx_load(const char *path, char *err, size_t err_size);
bool px_apx_save(const PxDocument *d, const char *path, char *err, size_t err_size);

#endif
