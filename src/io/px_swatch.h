/*
 * px_swatch.h — arquivos de amostras de cor (especificacao/19):
 *
 *   .aco  Color Swatches do Photoshop: big-endian; seção versão 1 (cores) e,
 *         em seguida, versão 2 (as mesmas cores com nome UTF-16).
 *   .ase  Adobe Swatch Exchange: "ASEF", blocos de cor e de grupo, floats big-endian.
 *
 * A leitura reconhece o formato pelo conteúdo e converte RGB, HSB, CMYK, Lab e
 * cinza para sRGB de 8 bits; outros espaços (catálogos de cores especiais) são
 * pulados. CMYK e Lab são aproximados, sem perfil de cor. A gravação escreve
 * sempre RGB com o nome de cada amostra.
 */
#ifndef PX_SWATCH_H
#define PX_SWATCH_H

#include "core/px_base.h"

#include <stddef.h>

#define PX_SWATCH_NAME 64    /* bytes UTF-8 com o '\0'; nomes maiores são cortados */
#define PX_SWATCH_MAX 4096   /* amostras aceitas num arquivo */

typedef struct PxSwatch {
    uint8_t rgb[3];
    char name[PX_SWATCH_NAME]; /* UTF-8; vazio = sem nome */
} PxSwatch;

typedef enum PxSwatchFormat {
    PX_SWATCH_ACO,
    PX_SWATCH_ASE,
    PX_SWATCH_FORMAT_COUNT
} PxSwatchFormat;

/* Lista nova (libere com free) e *count; NULL com a mensagem em err. Arquivo sem cores = lista vazia. */
PxSwatch *px_swatches_decode(const uint8_t *data, size_t size, int *count, char *err, size_t err_size);
/* Buffer novo (free) com as amostras no formato pedido. */
bool px_swatches_encode(const PxSwatch *swatches, int count, PxSwatchFormat format, uint8_t **data, size_t *size);

PxSwatch *px_swatches_load(const char *path, int *count, char *err, size_t err_size);
/* Grava com troca atômica (px_write_file_atomic). */
bool px_swatches_save(const char *path, const PxSwatch *swatches, int count, PxSwatchFormat format, char *err,
                      size_t err_size);

#endif
