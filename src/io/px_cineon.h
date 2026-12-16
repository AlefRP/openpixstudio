/*
 * px_cineon.h — Cineon (.cin) e DPX (.dpx): leitura de 10 e 16 bits nas duas
 * ordens de bytes, 1/3/4 canais e orientação 0 a 7; gravação em 16 bits RGB
 * (Cineon 16 bits para .cin e DPX 16 bits para .dpx).
 * Implementado a partir das especificações públicas Kodak Cineon e SMPTE
 * ST 268 (DPX) [P] e da ficha filtrada 05 [E].
 */
#ifndef PX_CINEON_H
#define PX_CINEON_H

#include "core/px_document.h"
#include "core/px_icc.h"

typedef enum PxCineonVariant {
    PX_CINEON_CIN = 0, /* .cin: cabeçalho Cineon de 0x800 bytes, big-endian */
    PX_CINEON_DPX,     /* .dpx: cabeçalho DPX 2.0 de 0x800 bytes, big-endian */
} PxCineonVariant;

/*
 * Lê um Cineon ou DPX (a variante e a ordem de bytes vêm da mágica) e devolve
 * um documento de uma camada "Fundo" em RGBA8. Arquivos de 16 bits marcam
 * color->depth_reduced (color pode ser NULL); orientações 4 a 7 trocam largura
 * e altura ao endireitar a imagem.
 */
PxDocument *px_cineon_load(const char *path, PxColorReport *color, char *err, size_t err_size);

/*
 * Codifica RGBA8 num arquivo de 16 bits por amostra, 3 canais RGB (cada valor
 * de 8 bits vira v·257), big-endian, cabeçalho de 0x800 bytes, linhas
 * alinhadas a 32 bits; alfa é composto sobre branco. Libere *out com free().
 */
bool px_cineon_encode(const PxRaster *flat, PxCineonVariant variant, uint8_t **out, size_t *out_size, char *err,
                      size_t err_size);

/* .cin ou .dpx */
bool px_cineon_is_path(const char *path);
/* PX_CINEON_CIN (.cin), PX_CINEON_DPX (.dpx) ou -1. */
int px_cineon_variant_for_path(const char *path);

#endif
