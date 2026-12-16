/*
 * edit_generated.h — camadas geradas: pixels produzidos pela interface junto com
 * os dados para produzi-los de novo (especificacao/15). Hoje: camadas de texto,
 * cujos pixels vêm do renderizador de fontes do Qt.
 *
 * O editor não interpreta `source_json`; só o guarda na camada. Enquanto a camada
 * tiver esses dados, pintura e efeitos são recusados (ver px_layer_accepts_pixels):
 * edita-se o texto, ou rasteriza-se a camada para tratá-la como pixels.
 */
#ifndef PX_EDIT_GENERATED_H
#define PX_EDIT_GENERATED_H

#include "editor/edit_limits.h"
#include "editor/editor.h"

#define EDIT_GENERATED_SOURCE_MAX (1024u * 1024u)

/*
 * Grava uma camada gerada e registra UM estado no histórico.
 *   layer_index < 0  → cria uma camada nova acima da ativa (rótulo "Inserir texto");
 *   layer_index >= 0 → substitui o conteúdo dessa camada, que precisa já ser
 *                      gerada e estar desbloqueada ("Editar texto").
 * `rgba` tem width × height pixels RGBA de 8 bits, alfa não pré-multiplicado, sem
 * espaço entre as linhas; é copiado. (x, y) é o canto da camada no documento.
 * Devolve false, com mensagem ao hospedeiro e sem alterar nada, se algo for inválido.
 */
bool edit_generated_layer_put(Editor *ed, int layer_index, const uint8_t *rgba, int width, int height, int x, int y,
                              const char *name, const char *source_json);

#endif
