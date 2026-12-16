/*
 * px_hdr.h — Radiance HDR (RGBE/XYZE): leitura de RGBE e XYZE com RLE novo e
 * RLE antigo; gravação em RGBE (RLE novo para larguras de 8 a 32767).
 * Implementado a partir da especificação pública Radiance (Ward) [P] e da
 * ficha filtrada knowledge-base/spec/05-codecs-e-formatos.md [E].
 */
#ifndef PX_HDR_H
#define PX_HDR_H

#include "core/px_document.h"

/*
 * Lê um Radiance HDR (.hdr/.pic) e devolve um documento de uma camada "Fundo"
 * em RGBA8. O valor linear é limitado a 0..1 e arredondado (sem exposição nem
 * gama); XYZE passa pela matriz XYZ→RGB linear sRGB [A].
 */
PxDocument *px_hdr_load(const char *path, char *err, size_t err_size);

/*
 * Codifica RGBA8 como Radiance HDR (RGBE, FORMAT=32-bit_rle_rgbe): cada canal
 * vira v / 255 em faixa linear, com RLE novo quando a largura está entre 8 e
 * 32767; alfa é composto sobre branco. Libere *out com free().
 */
bool px_hdr_encode(const PxRaster *flat, uint8_t **out, size_t *out_size, char *err, size_t err_size);

/* .hdr ou .pic */
bool px_hdr_is_path(const char *path);

#endif
