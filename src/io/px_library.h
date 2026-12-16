/*
 * px_library.h — arquivos das bibliotecas de pontas amostradas e de padrões
 * (especificacao/19). Os dois são PNG comuns:
 *
 *   ponta  → tons de cinza, preto = tinta cheia, branco = sem tinta. Na leitura
 *            vale qualquer PNG: tinta = (1 − luminosidade) × alfa.
 *   padrão → RGBA, como qualquer imagem.
 */
#ifndef PX_LIBRARY_H
#define PX_LIBRARY_H

#include "core/px_mask.h"
#include "core/px_raster.h"

#include <stddef.h>

/* Lado máximo aceito na leitura (px): pontas e padrões maiores são recusados. */
#define PX_LIBRARY_MAX_SIDE 2048

bool px_tip_save(const PxMask *tip, const char *path, char *err, size_t err_size);
PxMask *px_tip_load(const char *path, char *err, size_t err_size);
bool px_pattern_save(const PxRaster *pattern, const char *path, char *err, size_t err_size);
PxRaster *px_pattern_load(const char *path, char *err, size_t err_size);

#endif
