/* tool_registry.c — tabela de ferramentas e utilidades comuns. */
#include "core/px_composite.h"
#include "editor/tools/tool_internal.h"

#include <math.h>

static const ToolInfo k_tools[TOOL_COUNT] = {
    [TOOL_MOVE] = {"Mover", "Arraste para mover a camada ativa. Setas: 1 px (Shift: 10 px).", 'V',
                   &tool_move_ops},
    [TOOL_MARQUEE_RECT] = {"Letreiro retangular", "Shift: adicionar | Alt: subtrair | Shift+Alt: interseção", 'M',
                           &tool_marquee_ops},
    [TOOL_MARQUEE_ELLIPSE] = {"Letreiro elíptico", "Shift: adicionar | Alt: subtrair | Shift+Alt: interseção", 'M',
                              &tool_marquee_ops},
    [TOOL_LASSO] = {"Laço", "Desenhe o contorno com o mouse; ao soltar, a forma se fecha.", 'L',
                    &tool_lasso_ops},
    [TOOL_MAGIC_WAND] = {"Varinha mágica", "Clique para selecionar as cores parecidas.", 'W', &tool_magic_wand_ops},
    [TOOL_CROP] = {"Corte", "Arraste a área a manter. Enter aplica, Esc cancela.", 'C', &tool_crop_ops},
    [TOOL_EYEDROPPER] = {"Conta-gotas", "Clique: cor da frente | Alt+clique: cor de fundo.", 'I',
                         &tool_eyedropper_ops},
    [TOOL_BRUSH] = {"Pincel", "Shift+clique: reta desde o último ponto. [ e ] mudam o tamanho.", 'B',
                    &tool_paint_ops},
    [TOOL_PENCIL] = {"Lápis", "Ponta sem suavização, ideal para pixel art.", 'B', &tool_paint_ops},
    [TOOL_ERASER] = {"Borracha", "Apaga para transparente. [ e ] mudam o tamanho.", 'E', &tool_paint_ops},
    [TOOL_BUCKET] = {"Balde de tinta", "Clique para preencher a área parecida com a cor da frente.", 'G',
                     &tool_bucket_ops},
    [TOOL_GRADIENT] = {"Degradê", "Arraste do início ao fim do degradê.", 'G', &tool_gradient_ops},
    [TOOL_HAND] = {"Mão", "Arraste para mover a vista. Atalho temporário: segure Espaço.", 'H', &tool_hand_ops},
    [TOOL_ZOOM] = {"Zoom", "Clique aproxima | Alt+clique afasta | roda do mouse em qualquer ferramenta.", 'Z',
                   &tool_zoom_ops},
    [TOOL_CLONE] = {"Carimbo", "Alt+clique define a origem; arraste para clonar na camada ativa.", 'S',
                   &tool_clone_ops},
    [TOOL_POLYGON_LASSO] = {"Laço poligonal",
                            "Clique cria vértices. Enter ou clique duplo fecha; Esc cancela; Backspace volta um.", 'L',
                            &tool_polygon_lasso_ops},
    [TOOL_SHAPE_RECT] = {"Retângulo", "Shift: quadrado | Alt: a partir do centro | cor da frente", 'U',
                         &tool_shape_ops},
    [TOOL_SHAPE_ELLIPSE] = {"Elipse", "Shift: círculo | Alt: a partir do centro | cor da frente", 'U',
                            &tool_shape_ops},
    [TOOL_SHAPE_LINE] = {"Linha", "Shift: ângulos de 45° | largura na barra de opções", 'U', &tool_shape_ops},
    [TOOL_SHAPE_POLYGON] = {"Polígono", "Arraste do centro para fora | Shift: ângulos de 15° | lados e estrela na barra",
                            'U', &tool_shape_ops},
    [TOOL_PEN] = {"Caneta",
                  "Clique: canto | arraste: curva | Enter ou clique no 1º ponto fecha | Esc cancela", 'P',
                  &tool_pen_ops},
    [TOOL_DIRECT_SELECT] = {"Seleção direta",
                            "Arraste pontos e alças da forma | Alt: alças soltas | Delete apaga o ponto", 'A',
                            &tool_direct_ops},
    /* leva 3 (especificacao/18) */
    [TOOL_SPOT_HEAL] = {"Recuperação para manchas",
                        "Pinte sobre a imperfeição; ao soltar, ela some com a textura em volta.", 'J',
                        &tool_spot_heal_ops},
    [TOOL_HEAL] = {"Pincel de recuperação", "Alt+clique define a origem; a amostra assume os tons da área.", 'J',
                   &tool_heal_ops},
    [TOOL_PATCH] = {"Correção", "Selecione a área a corrigir e arraste a seleção até uma área boa.", 'J',
                    &tool_patch_ops},
    [TOOL_DODGE] = {"Superexposição", "Clareia por onde passa. Faixa e exposição na barra de opções.", 'O',
                    &tool_paint_ops},
    [TOOL_BURN] = {"Subexposição", "Escurece por onde passa. Faixa e exposição na barra de opções.", 'O',
                   &tool_paint_ops},
    [TOOL_SPONGE] = {"Esponja", "Satura ou dessatura por onde passa.", 'O', &tool_paint_ops},
    [TOOL_BLUR] = {"Desfoque", "Suaviza por onde passa; passar de novo desfoca mais.", 'R', &tool_paint_ops},
    [TOOL_SHARPEN] = {"Nitidez", "Realça detalhes por onde passa; use pouca intensidade.", 'R',
                      &tool_paint_ops},
    [TOOL_SMUDGE] = {"Borrar", "Arrasta a cor como um dedo na tinta fresca.", 'R', &tool_paint_ops},
    /* leva 3b (especificacao/19) */
    [TOOL_HISTORY_BRUSH] = {"Pincel do histórico",
                            "Pinta com os pixels do estado de origem marcado no painel Histórico.", 'Y',
                            &tool_paint_ops},
    [TOOL_BG_ERASER] = {"Borracha de fundo", "Apaga só as cores parecidas com a do centro da ponta.", 'E',
                        &tool_paint_ops},
    [TOOL_MAGIC_ERASER] = {"Borracha mágica", "Clique para apagar as cores parecidas com a clicada.", 'E',
                           &tool_magic_eraser_ops},
    [TOOL_COLOR_REPLACE] = {"Substituição de cor",
                            "Troca matiz e saturação das cores parecidas pela cor da frente.", 'B', &tool_paint_ops},
    [TOOL_RED_EYE] = {"Olhos vermelhos", "Clique no olho ou arraste um retângulo em volta dele.", 'J',
                      &tool_red_eye_ops},
    [TOOL_MAGNETIC_LASSO] = {"Laço magnético",
                             "Clique e contorne: o laço segue as bordas. Enter fecha; Esc cancela; Backspace volta.",
                             'L', &tool_magnetic_lasso_ops},
    [TOOL_QUICK_SELECT] = {"Seleção rápida", "Pinte sobre a área: a seleção cresce até as bordas. Alt subtrai.", 'W',
                           &tool_quick_select_ops},
    [TOOL_PATTERN_STAMP] = {"Carimbo de padrão", "Pinta com o padrão escolhido (Editar > Definir padrão).", 'S',
                            &tool_paint_ops},
};

const ToolInfo *tool_info(ToolId id) { return &k_tools[(unsigned)id < TOOL_COUNT ? id : 0]; }

int tool_for_key(char key, ToolId current) {
    int first = -1;
    bool same_group = k_tools[current].key == key;
    for (int i = 0; i < TOOL_COUNT; ++i) {
        if (k_tools[i].key != key) continue;
        if (first < 0) first = i;
        if (same_group && i > (int)current) return i;
    }
    return first;
}

PxSelOp tool_selection_op(const Editor *ed, int mods) {
    bool shift = (mods & ED_MOD_SHIFT) != 0, alt = (mods & ED_MOD_ALT) != 0;
    if (shift && alt) return PX_SEL_INTERSECT;
    if (shift) return PX_SEL_ADD;
    if (alt) return PX_SEL_SUBTRACT;
    return ed->ts.selection_mode;
}

bool tool_moved(float sx0, float sy0, const PointerEvent *e) {
    return fabsf(e->sx - sx0) > 2.0f || fabsf(e->sy - sy0) > 2.0f;
}

PxRaster *tool_sample_source(const PxDocument *d, bool all_layers) {
    return all_layers ? px_composite(d) : px_layer_to_canvas(d, d->active);
}

#define SNAP_SCREEN_DISTANCE 8.0f

/* Guarda o candidato mais perto de value, se estiver dentro da tolerância. */
static void consider(float value, float line, float tolerance, float *best) {
    float delta = line - value;
    if (fabsf(delta) <= tolerance && fabsf(delta) < fabsf(*best)) *best = delta;
}

bool tool_snap_delta(const Editor *ed, bool vertical_lines, float value, float *delta) {
    *delta = 0.0f;
    const Session *s = editor_session(ed);
    if (!s || !ed->prefs.snap || !isfinite(value)) return false;
    const PxDocument *d = s->doc;
    const float tolerance = SNAP_SCREEN_DISTANCE / px_maxf(s->view.zoom, 0.01f);
    float best = INFINITY;
    if (ed->prefs.snap_guides)
        for (int i = 0; i < d->guide_count; ++i)
            if (d->guides[i].vertical == vertical_lines) consider(value, d->guides[i].position, tolerance, &best);
    if (ed->prefs.snap_bounds) {
        consider(value, 0.0f, tolerance, &best);
        consider(value, (float)(vertical_lines ? d->width : d->height), tolerance, &best);
    }
    if (ed->prefs.snap_grid && ed->prefs.grid_step > 0) {
        float step = (float)ed->prefs.grid_step;
        consider(value, roundf(value / step) * step, tolerance, &best);
    }
    if (!isfinite(best)) return false;
    *delta = best;
    return true;
}

void tool_snap_point(const Editor *ed, float *x, float *y) {
    float dx, dy;
    if (tool_snap_delta(ed, true, *x, &dx)) *x += dx;
    if (tool_snap_delta(ed, false, *y, &dy)) *y += dy;
}

/* Suavização: a ponta segue o ponteiro a até 60 px de tela (especificacao/18). */
#define SMOOTHING_SCREEN_PX 60.0f

float tool_smoothing_radius(const Editor *ed, const PxBrush *brush) {
    const Session *s = editor_session(ed);
    if (!s || !brush) return 0.0f;
    return px_clamp01(brush->smoothing) * SMOOTHING_SCREEN_PX / px_maxf(s->view.zoom, 0.01f);
}

const PxBrush *tool_brush(const Editor *ed, ToolId tool) {
    const ToolSettings *t = &ed->ts;
    switch (tool) {
    case TOOL_PENCIL: return &t->pencil;
    case TOOL_ERASER: return &t->eraser;
    case TOOL_CLONE: return &t->clone;
    case TOOL_SPOT_HEAL: return &t->spot_heal;
    case TOOL_HEAL: return &t->heal;
    case TOOL_DODGE: return &t->dodge;
    case TOOL_BURN: return &t->burn;
    case TOOL_SPONGE: return &t->sponge;
    case TOOL_BLUR: return &t->blur;
    case TOOL_SHARPEN: return &t->sharpen;
    case TOOL_SMUDGE: return &t->smudge;
    case TOOL_HISTORY_BRUSH: return &t->history;
    case TOOL_BG_ERASER: return &t->bg_eraser;
    case TOOL_COLOR_REPLACE: return &t->color_replace;
    case TOOL_QUICK_SELECT: return &t->quick_select;
    case TOOL_PATTERN_STAMP: return &t->pattern_stamp;
    default: return &t->brush;
    }
}

bool tool_pixels_only(Editor *ed) {
    const Session *s = editor_session(ed);
    if (s->quick_mask || (s->paint_target == SESSION_TARGET_MASK && px_doc_active_layer(s->doc)->mask)) {
        editor_status(ed, "%s trabalha nos pixels da camada, não em máscaras.", tool_info(ed->drag_tool)->name);
        return false;
    }
    return editor_require_unlocked(ed);
}

PxRect tool_rect(float x0, float y0, float x1, float y1) {
    return px_rect_from_corners((int)lroundf(x0), (int)lroundf(y0), (int)lroundf(x1), (int)lroundf(y1));
}
