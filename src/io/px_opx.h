/*
 * px_opx.h — formato de projeto do OpenPix Studio (.opx).
 * Projetos antigos (.apx/"APX1" e .phx/"PHX1") são lidos; a gravação é sempre .opx.
 * Especificação: especificacao/09-formatos-de-arquivo.md.
 */
#ifndef PX_OPX_H
#define PX_OPX_H

#include "core/px_document.h"

#define PX_PROJECT_EXT ".opx"
/* Extensões dos nomes anteriores: abrem, mas "Salvar" pede um .opx novo. */
#define PX_LEGACY_PROJECT_EXT ".apx"
#define PX_OLDEST_PROJECT_EXT ".phx"

/* Serialização em memória (testável sem disco). *data deve ser liberado com free(). */
bool px_opx_encode(const PxDocument *d, uint8_t **data, size_t *size);
PxDocument *px_opx_decode(const uint8_t *data, size_t size, char *err, size_t err_size);

/* Atalhos que leem/gravam o arquivo. */
PxDocument *px_opx_load(const char *path, char *err, size_t err_size);
bool px_opx_save(const PxDocument *d, const char *path, char *err, size_t err_size);

#endif
