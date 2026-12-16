/*
 * edit_shape.h — camadas de forma (especificacao/26): criar a partir de um caminho
 * e trocar o caminho, cada uma um estado no histórico.
 */
#ifndef PX_EDIT_SHAPE_H
#define PX_EDIT_SHAPE_H

#include "editor/editor.h"

typedef enum EdShapeKind {
    ED_SHAPE_RECT,    /* x, y, largura, altura, raio do canto */
    ED_SHAPE_ELLIPSE, /* x, y, largura, altura */
    ED_SHAPE_POLYGON, /* centro x, centro y, raio, lados, estrela, ângulo */
    ED_SHAPE_LINE,    /* x0, y0, x1, y1, largura */
    ED_SHAPE_PATH,    /* forma serializada de px_path.h */
    ED_SHAPE_KIND_COUNT
} EdShapeKind;

/* Caminho (coordenadas do documento) a partir dos parâmetros; NULL se não servirem. */
PxPath *edit_shape_build(EdShapeKind kind, const float *params, int count);
/* Nova camada de forma acima da ativa, cor RGBA 0..1 (NULL = cor da frente). Índice ou -1. */
int edit_shape_add(Editor *ed, const PxPath *path, const float color[4], const char *name);
/* O mesmo, chamado por uma ferramenta no meio do próprio gesto (a caneta fecha no clique). */
int edit_shape_add_from_tool(Editor *ed, const PxPath *path, const float color[4], const char *name);
/* Troca o caminho da camada de forma `index`. */
bool edit_shape_set_path(Editor *ed, int index, const PxPath *path);
/* Transformação livre da forma ativa: a caixa do caminho (âncoras e alças) vai para os quatro
 * cantos (x, y × 4: sup. esq., sup. dir., inf. dir., inf. esq.), sem reamostrar pixels.
 * Um estado “Transformar forma”; os mesmos cantos não gravam nada. */
bool edit_shape_transform_quad(Editor *ed, const double quad[8]);
/* Composição com a forma transformada, sem mudar o documento; NULL se inválido. */
PxRaster *edit_shape_transform_quad_preview(Editor *ed, const double quad[8]);

#endif
