/*
 * px_io.h — fachada da camada de arquivos: escolhe o leitor pela extensão.
 * Para gravar, use px_opx_save (projeto) ou px_image_export (imagem).
 */
#ifndef PX_IO_H
#define PX_IO_H

#include "io/px_file.h"
#include "io/px_image.h"
#include "io/px_opx.h"
#include "core/px_lut.h"

/* .opx (ou os antigos .apx e .phx) → projeto; .psd/.psb → camadas do PSD; o resto → imagem.
 * NULL em erro (mensagem em err). */
PxDocument *px_io_open(const char *path, char *err, size_t err_size);
/* Como px_io_open; `note` recebe o que não teve equivalente na leitura ("" se nada). */
PxDocument *px_io_open_noted(const char *path, char *err, size_t err_size, char *note, size_t note_size);

/* Tabela de consulta de cores de um arquivo .cube (especificacao/29). NULL com o motivo em err. */
PxLut *px_lut_load(const char *path, char *err, size_t err_size);

#endif
