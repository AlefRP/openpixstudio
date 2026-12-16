/*
 * px_file.h — arquivos e caminhos. Caminhos são sempre UTF-8; no Windows são
 * convertidos para UTF-16 na hora de abrir (aceita nomes com acentos).
 */
#ifndef PX_FILE_H
#define PX_FILE_H

#include <stdio.h>

#include "core/px_base.h"

FILE *px_fopen(const char *path, const char *mode);
bool px_remove_file(const char *path);

/* Lê o arquivo inteiro; libere com free(). NULL em erro. */
uint8_t *px_read_file(const char *path, size_t *size);
/* Grava o buffer inteiro (cria ou substitui o arquivo). */
bool px_write_file(const char *path, const void *data, size_t size);
/*
 * Como px_write_file, mas o destino só é trocado depois que tudo foi gravado:
 * escreve em "<path>.tmp" e renomeia por cima. Se faltar disco ou permissão no
 * meio, o arquivo que já existia continua inteiro.
 */
bool px_write_file_atomic(const char *path, const void *data, size_t size);

/* ext inclui o ponto (".apx"); comparação sem diferenciar maiúsculas. */
bool px_path_has_ext(const char *path, const char *ext);
const char *px_path_basename(const char *path);

/* Formata uma mensagem de erro em err (que pode ser NULL). */
void px_set_error(char *err, size_t err_size, const char *fmt, ...);

/* Orçamento de memória para leitura/decodificação de arquivos. */
size_t px_memory_budget(void);           /* ~3/4 da RAM física; nunca menos de 256 MiB */
bool px_budget_allows(size_t bytes);     /* true se bytes <= px_memory_budget() */
void px_memory_budget_set(size_t bytes); /* teste: 0 = automático de novo */

#endif
