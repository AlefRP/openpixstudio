/*
 * px_pnm.h — família Netpbm: P1–P6 (PBM/PGM/PPM), P7 PAM e PFM (PF/Pf).
 * Leitura de P1–P7 e PF/Pf; gravação em P4/P5/P6/P7/PF (até 3 canais).
 * Implementado a partir das especificações públicas Netpbm [P] e da ficha
 * filtrada knowledge-base/spec/05-codecs-e-formatos.md [E].
 */
#ifndef PX_PNM_H
#define PX_PNM_H

#include "core/px_document.h"
#include "core/px_icc.h"

typedef enum PxPnmVariant {
    PX_PNM_PBM = 0, /* P4: 1 bit preto/branco */
    PX_PNM_PGM,     /* P5: cinza de 8 bits */
    PX_PNM_PPM,     /* P6: RGB de 8 bits (também .pnm) */
    PX_PNM_PAM,     /* P7: RGB de 8 bits, DEPTH 3 */
    PX_PNM_PFM,     /* PF: RGB em float de 32 bits */
} PxPnmVariant;

/*
 * Lê P1–P7 ou PF/Pf (a variante vem da mágica, não da extensão) e devolve um
 * documento de uma camada "Fundo" em RGBA8. MAXVAL > 255 e PFM são reduzidos
 * a 8 bits; para 16 bits, color->depth_reduced avisa (color pode ser NULL).
 */
PxDocument *px_pnm_load(const char *path, PxColorReport *color, char *err, size_t err_size);

/*
 * Codifica RGBA8 na variante pedida: P4 (1 bit), P5 (cinza), P6 (RGB),
 * P7 (PAM RGB, 3 canais) ou PF (float 32 bits, escala -1.0000, linhas de baixo
 * para cima). Alfa é composto sobre branco. Libere *out com free().
 */
bool px_pnm_encode(const PxRaster *flat, PxPnmVariant variant, uint8_t **out, size_t *out_size, char *err,
                   size_t err_size);

/* Variante de gravação pela extensão (.pbm .pgm .ppm .pnm .pam .pfm); -1 se não for PNM. */
int px_pnm_variant_for_path(const char *path);
/* .pbm, .pgm, .ppm, .pnm, .pam ou .pfm */
bool px_pnm_is_path(const char *path);

#endif
