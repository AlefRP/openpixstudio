/*
 * px_tiff.h — TIFF baseline de 8 e 16 bits por canal.
 * Implementado a partir da especificação pública TIFF 6.0 [P]; não deriva de
 * material de engenharia reversa.
 */
#ifndef PX_TIFF_H
#define PX_TIFF_H

#include "core/px_document.h"
#include "core/px_icc.h"

/*
 * Lê a primeira imagem de um TIFF de 8 ou 16 bits por canal em strips (sem tiles):
 * RGB, RGBA, cinza e cinza+alfa. Compressão: sem compressão, PackBits, LZW e
 * Deflate (zlib). Preditor horizontal (2) é desfeito. 16 bits viram 8 com
 * arredondamento e color->depth_reduced avisa.
 */
PxDocument *px_tiff_load(const char *path, char *err, size_t err_size);
/* Idem, convertendo o perfil ICC da etiqueta 34675 para sRGB (px_icc.h); color pode ser NULL. */
PxDocument *px_tiff_load_color(const char *path, PxColorReport *color, char *err, size_t err_size);

/* TIFF baseline 8 bits RGBA, sem compressão, em memória (libere *out com free()). */
bool px_tiff_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size);
/* Idem com 8 ou 16 bits por canal; em 16, cada valor v vira v·257 (255 → 65535). */
bool px_tiff_encode_depth(const PxRaster *flat, int depth, uint8_t **out, size_t *out_size, char *err,
                          size_t err_size);

/* Grava a composição como TIFF baseline 8 bits RGBA, sem compressão. */
bool px_tiff_export(const PxRaster *flat, const char *path, char *err, size_t err_size);

/* PackBits (Apple), usado também pelo PSD: true só se `out` ficar exatamente cheio. */
bool px_packbits_decode(const uint8_t *in, size_t in_size, uint8_t *out, size_t out_size);

/* .tif ou .tiff */
bool px_tiff_is_path(const char *path);

#endif
