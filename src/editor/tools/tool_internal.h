/*
 * tool_internal.h — uso exclusivo dos arquivos tool_*.c: as tabelas de cada
 * ferramenta e utilidades comuns entre elas.
 */
#ifndef PX_TOOL_INTERNAL_H
#define PX_TOOL_INTERNAL_H

#include "editor/editor.h"

extern const ToolOps tool_move_ops;
extern const ToolOps tool_marquee_ops; /* retangular e elíptico */
extern const ToolOps tool_lasso_ops;
extern const ToolOps tool_polygon_lasso_ops;
extern const ToolOps tool_magic_wand_ops;
extern const ToolOps tool_crop_ops;
extern const ToolOps tool_eyedropper_ops;
extern const ToolOps tool_paint_ops; /* pincel, lápis e borracha */
extern const ToolOps tool_clone_ops;
extern const ToolOps tool_bucket_ops;
extern const ToolOps tool_gradient_ops;
extern const ToolOps tool_hand_ops;
extern const ToolOps tool_zoom_ops;
extern const ToolOps tool_shape_ops; /* retângulo, elipse e linha */
extern const ToolOps tool_pen_ops;
extern const ToolOps tool_spot_heal_ops; /* recuperação para manchas */
extern const ToolOps tool_heal_ops;      /* pincel de recuperação */
extern const ToolOps tool_patch_ops;     /* correção */
extern const ToolOps tool_magic_eraser_ops; /* especificacao/19 */
extern const ToolOps tool_red_eye_ops;
extern const ToolOps tool_magnetic_lasso_ops;
extern const ToolOps tool_quick_select_ops;
extern const ToolOps tool_direct_ops;

/* Modo de seleção do gesto: Shift adiciona, Alt subtrai, os dois intersectam;
 * sem modificador vale o modo escolhido na barra de opções. */
PxSelOp tool_selection_op(const Editor *ed, int mods);

/* true quando o mouse andou mais que alguns pixels de tela desde (sx0, sy0). */
bool tool_moved(float sx0, float sy0, const PointerEvent *e);

/* Imagem do tamanho do documento usada como amostra: composição ou só a camada ativa. */
PxRaster *tool_sample_source(const PxDocument *d, bool all_layers);

/* Raio da suavização do traço, em px do documento, para o zoom atual. */
float tool_smoothing_radius(const Editor *ed, const PxBrush *brush);
/* Pincel da ferramenta (o do Pincel para as que não pintam). */
const PxBrush *tool_brush(const Editor *ed, ToolId tool);
/* Retoque e recuperação só alteram pixels: recusa máscara rápida, alvo máscara e
 * camada bloqueada, avisando na barra de status. */
bool tool_pixels_only(Editor *ed);

/* Retângulo de pixels entre dois pontos da imagem (arredondados). */
PxRect tool_rect(float x0, float y0, float x1, float y1);

/*
 * Encaixe (especificacao/17): quanto falta para `value` chegar à linha mais
 * próxima — guia, linha da grade ou borda do documento — dentro de 8 pixels de
 * tela. vertical_lines escolhe linhas verticais (compara posições x) ou
 * horizontais (y). false, com *delta = 0, se nada estiver perto ou o encaixe
 * estiver desligado.
 */
bool tool_snap_delta(const Editor *ed, bool vertical_lines, float value, float *delta);
/* Ponto encaixado nos dois eixos, de forma independente. */
void tool_snap_point(const Editor *ed, float *x, float *y);

#endif
