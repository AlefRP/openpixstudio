/*
 * editor_settings.c — a tabela das opções de ferramenta e de preferência.
 *
 * A ordem da tabela é a ordem das chaves em "settings" no estado JSON.
 */
#include "editor/editor_settings.h"

#include <math.h>
#include <string.h>

/* Campos de enumeração (faixa de tons, modo de seleção, tipo de degradê) são lidos e
 * gravados como int; o tamanho é conferido aqui. */
_Static_assert(sizeof(PxToneRange) == sizeof(int), "PxToneRange deve ter o tamanho de int");
_Static_assert(sizeof(PxSelOp) == sizeof(int), "PxSelOp deve ter o tamanho de int");
_Static_assert(sizeof(PxGradientKind) == sizeof(int), "PxGradientKind deve ter o tamanho de int");

#define BRUSH_AT(field, variant) ED_SETTING_BRUSH, variant, offsetof(PxBrush, field)
#define TOOL_AT(field, variant) ED_SETTING_TOOL, variant, offsetof(ToolSettings, field)
#define PREFS_AT(field, variant) ED_SETTING_PREFS, variant, offsetof(Preferences, field)
#define BRUSH(field) BRUSH_AT(field, ED_SETTING_PLAIN)
#define TOOL(field) TOOL_AT(field, ED_SETTING_PLAIN)
#define PREFS(field) PREFS_AT(field, ED_SETTING_PLAIN)

/* nome, tipo, onde (fonte, variante, campo), mínimo, máximo, aparece no estado */
static const EdSettingInfo k_settings[] = {
    /* pincel da ferramenta ativa */
    {"size", ED_SETTING_FLOAT, BRUSH(size), 1, 1000, true},
    {"hardness", ED_SETTING_FLOAT, BRUSH(hardness), 0, 1, true},
    {"opacity", ED_SETTING_FLOAT, BRUSH(opacity), 0.01f, 1, true},
    {"flow", ED_SETTING_FLOAT, BRUSH(flow), 0.01f, 1, true},
    {"spacing", ED_SETTING_FLOAT, BRUSH(spacing), 0.01f, 2, true},
    {"angle", ED_SETTING_FLOAT, BRUSH(angle), -180, 180, true},
    {"roundness", ED_SETTING_FLOAT, BRUSH(roundness), 0.01f, 1, true},
    {"min_size", ED_SETTING_FLOAT, BRUSH(min_size), 0, 1, true},
    {"smoothing", ED_SETTING_FLOAT, BRUSH(smoothing), 0, 1, true},
    {"pressure_size", ED_SETTING_BOOL, BRUSH(pressure_size), 0, 1, true},
    {"pressure_opacity", ED_SETTING_BOOL, BRUSH(pressure_opacity), 0, 1, true},
    /* retoque, seleção e preenchimento */
    {"range", ED_SETTING_INT, TOOL(tone_range), 0, PX_TONE_COUNT - 1, true},
    {"saturate", ED_SETTING_BOOL, TOOL(sponge_saturate), 0, 1, true},
    {"finger", ED_SETTING_BOOL, TOOL(smudge_finger), 0, 1, true},
    {"selection", ED_SETTING_INT, TOOL(selection_mode), 0, 3, true},
    {"tolerance", ED_SETTING_INT, TOOL_AT(wand_tolerance, ED_SETTING_TOLERANCE), 0, 255, true},
    {"contiguous", ED_SETTING_BOOL, TOOL_AT(wand_contiguous, ED_SETTING_CONTIGUOUS), 0, 1, true},
    {"all_layers", ED_SETTING_BOOL, TOOL_AT(wand_all_layers, ED_SETTING_ALL_LAYERS), 0, 1, true},
    {"gradient", ED_SETTING_INT, TOOL(gradient_kind), 0, PX_GRADIENT_COUNT - 1, true},
    {"transparent", ED_SETTING_BOOL, TOOL(gradient_to_transparent), 0, 1, true},
    {"reverse", ED_SETTING_BOOL, TOOL(gradient_reverse), 0, 1, true},
    {"fill_opacity", ED_SETTING_FLOAT, TOOL_AT(gradient_opacity, ED_SETTING_FILL_OPACITY), 0.01f, 1, true},
    {"shape_opacity", ED_SETTING_FLOAT, TOOL(shape_opacity), 0.01f, 1, true},
    {"line_width", ED_SETTING_FLOAT, TOOL(line_width), 1, 1000, true},
    {"new_layer", ED_SETTING_BOOL, TOOL(shape_new_layer), 0, 1, true},
    /* especificacao/26 */
    {"shape_vector", ED_SETTING_BOOL, TOOL(shape_vector), 0, 1, true},
    {"corner_radius", ED_SETTING_FLOAT, TOOL(corner_radius), 0, 1000, true},
    {"sides", ED_SETTING_INT, TOOL(polygon_sides), 3, 100, true},
    {"star", ED_SETTING_FLOAT, TOOL(polygon_star), 0, 0.99f, true},
    {"pen_shape", ED_SETTING_BOOL, TOOL(pen_shape), 0, 1, true},
    /* leva 3b (especificacao/19) */
    {"tip", ED_SETTING_INT, BRUSH_AT(tip, ED_SETTING_TIP), 0, 0, true},
    {"symmetry", ED_SETTING_INT, TOOL(symmetry), 0, PX_SYMMETRY_VERTICAL | PX_SYMMETRY_HORIZONTAL, true},
    {"sample_once", ED_SETTING_BOOL, TOOL_AT(bg_sample_once, ED_SETTING_SAMPLE_ONCE), 0, 1, true},
    {"protect_fg", ED_SETTING_BOOL, TOOL(bg_protect_fg), 0, 1, true},
    {"pupil", ED_SETTING_FLOAT, TOOL(red_eye_pupil), 0.01f, 1, true},
    {"darken", ED_SETTING_FLOAT, TOOL(red_eye_darken), 0.01f, 1, true},
    {"lasso_width", ED_SETTING_FLOAT, TOOL(lasso_width), 1, 256, true},
    {"lasso_contrast", ED_SETTING_FLOAT, TOOL(lasso_contrast), 0.01f, 1, true},
    {"lasso_frequency", ED_SETTING_INT, TOOL(lasso_frequency), 0, 100, true},
    {"pattern", ED_SETTING_INT, TOOL_AT(pattern, ED_SETTING_PATTERN), 0, 0, true},
    {"aligned", ED_SETTING_BOOL, TOOL(pattern_aligned), 0, 1, true},
    /* preferências: aceitas por qx_setting, fora do estado das ferramentas */
    {"snap", ED_SETTING_BOOL, PREFS(snap), 0, 1, false},
    {"snap_guides", ED_SETTING_BOOL, PREFS(snap_guides), 0, 1, false},
    {"snap_grid", ED_SETTING_BOOL, PREFS(snap_grid), 0, 1, false},
    {"snap_bounds", ED_SETTING_BOOL, PREFS(snap_bounds), 0, 1, false},
    {"grid_step", ED_SETTING_INT, PREFS(grid_step), 1, 4096, false},
    {"jpeg_quality", ED_SETTING_INT, PREFS(jpeg_quality), 1, 100, false},
};

const EdSettingInfo *ed_settings(int *count) {
    if (count) *count = (int)PX_ARRAY_LEN(k_settings);
    return k_settings;
}

const EdSettingInfo *ed_setting_find(const char *name) {
    if (!name) return NULL;
    for (size_t i = 0; i < PX_ARRAY_LEN(k_settings); ++i)
        if (strcmp(k_settings[i].name, name) == 0) return &k_settings[i];
    return NULL;
}

/* Ferramentas da leva 3b com valores próprios; NULL = os compartilhados. */
static void own_match(ToolSettings *t, ToolId tool, int **tolerance, bool **contiguous, bool **all_layers) {
    *tolerance = NULL;
    *contiguous = NULL;
    *all_layers = NULL;
    switch (tool) {
    case TOOL_BG_ERASER:
        *tolerance = &t->bg_tolerance;
        *contiguous = &t->bg_contiguous;
        break;
    case TOOL_COLOR_REPLACE:
        *tolerance = &t->replace_tolerance;
        *contiguous = &t->replace_contiguous;
        break;
    case TOOL_MAGIC_ERASER:
        *tolerance = &t->magic_tolerance;
        *contiguous = &t->magic_contiguous;
        *all_layers = &t->magic_all_layers;
        break;
    case TOOL_QUICK_SELECT: *all_layers = &t->quick_all_layers; break;
    default: break;
    }
}

/* Campos de uma opção para a ferramenta ativa: o que o estado lê e os que a gravação
 * alcança (um, ou os compartilhados entre ferramentas). */
typedef struct EdSettingFields {
    const void *read;
    void *write[3];
    int count;
} EdSettingFields;

static bool resolve(Editor *ed, const EdSettingInfo *s, EdSettingFields *out) {
    ToolSettings *t = &ed->ts;
    int *tolerance = NULL;
    bool *contiguous = NULL, *all_layers = NULL;
    out->count = 1;
    switch (s->variant) {
    case ED_SETTING_TOLERANCE:
        own_match(t, ed->tool, &tolerance, &contiguous, &all_layers);
        if (tolerance) {
            out->read = out->write[0] = tolerance;
            return true;
        }
        out->read = ed->tool == TOOL_BUCKET ? (const void *)&t->bucket_tolerance : (const void *)&t->wand_tolerance;
        out->write[0] = &t->wand_tolerance;
        out->write[1] = &t->bucket_tolerance;
        out->count = 2;
        return true;
    case ED_SETTING_CONTIGUOUS:
        own_match(t, ed->tool, &tolerance, &contiguous, &all_layers);
        if (contiguous) {
            out->read = out->write[0] = contiguous;
            return true;
        }
        out->read = ed->tool == TOOL_BUCKET ? (const void *)&t->bucket_contiguous : (const void *)&t->wand_contiguous;
        out->write[0] = &t->wand_contiguous;
        out->write[1] = &t->bucket_contiguous;
        out->count = 2;
        return true;
    case ED_SETTING_ALL_LAYERS:
        own_match(t, ed->tool, &tolerance, &contiguous, &all_layers);
        if (all_layers) {
            out->read = out->write[0] = all_layers;
            return true;
        }
        out->read = ed->tool == TOOL_EYEDROPPER ? (const void *)&t->eyedropper_all_layers
                   : ed->tool == TOOL_BUCKET     ? (const void *)&t->bucket_all_layers
                                                : (const void *)&t->wand_all_layers;
        out->write[0] = &t->wand_all_layers;
        out->write[1] = &t->bucket_all_layers;
        out->write[2] = &t->eyedropper_all_layers;
        out->count = 3;
        return true;
    case ED_SETTING_FILL_OPACITY:
        if (ed->tool == TOOL_MAGIC_ERASER) {
            out->read = out->write[0] = &t->magic_opacity;
            return true;
        }
        out->read = ed->tool == TOOL_BUCKET ? (const void *)&t->bucket_opacity : (const void *)&t->gradient_opacity;
        out->write[0] = &t->gradient_opacity;
        out->write[1] = &t->bucket_opacity;
        out->count = 2;
        return true;
    case ED_SETTING_SAMPLE_ONCE:
        out->read = out->write[0] = ed->tool == TOOL_COLOR_REPLACE ? (void *)&t->replace_sample_once
                                                                  : (void *)&t->bg_sample_once;
        return true;
    case ED_SETTING_PLAIN:
    case ED_SETTING_TIP:
    case ED_SETTING_PATTERN: {
        char *base = (char *)&ed->prefs;
        if (s->source == ED_SETTING_BRUSH) base = (char *)editor_brush(ed, ed->tool);
        else if (s->source == ED_SETTING_TOOL) base = (char *)t;
        if (!base) return false; /* ferramenta que não pinta */
        out->read = out->write[0] = base + s->offset;
        return true;
    }
    }
    return false;
}

/* O limite superior: o da tabela, ou o da biblioteca para ponta e padrão. */
static float upper(const Editor *ed, const EdSettingInfo *s) {
    if (s->variant == ED_SETTING_TIP) return (float)ed->tip_count;
    if (s->variant == ED_SETTING_PATTERN) return (float)px_maxi(0, ed->pattern_count - 1);
    return s->max;
}

static float load(const EdSettingInfo *s, const void *field) {
    switch (s->kind) {
    case ED_SETTING_FLOAT: return *(const float *)field;
    case ED_SETTING_BOOL: return *(const bool *)field ? 1.0f : 0.0f;
    case ED_SETTING_INT: {
        int v;
        memcpy(&v, field, sizeof v); /* enumerações são lidas como int */
        return (float)v;
    }
    }
    return 0.0f;
}

static void store(const EdSettingInfo *s, void *field, float value, float max) {
    switch (s->kind) {
    case ED_SETTING_FLOAT: *(float *)field = px_clampf(value, s->min, max); break;
    case ED_SETTING_BOOL: *(bool *)field = value != 0; break;
    case ED_SETTING_INT: {
        /* O limite vem antes da conversão: um float fora da faixa de int nunca é convertido. */
        int v = (int)px_clampf(value, s->min, max);
        memcpy(field, &v, sizeof v); /* enumerações são gravadas como int */
        break;
    }
    }
}

bool ed_setting_set(Editor *ed, const char *name, float value) {
    if (!name || !isfinite(value)) return false;
    const EdSettingInfo *s = ed_setting_find(name);
    if (!s) return false;
    EdSettingFields fields;
    if (!resolve(ed, s, &fields)) return false;
    const float max = upper(ed, s);
    for (int i = 0; i < fields.count; ++i) store(s, fields.write[i], value, max);
    return true;
}

float ed_setting_get(Editor *ed, const EdSettingInfo *s) {
    if (s->source == ED_SETTING_BRUSH && !editor_brush(ed, ed->tool))
        return load(s, (const char *)&ed->ts.brush + s->offset); /* ferramenta que não pinta: o pincel padrão */
    EdSettingFields fields;
    if (!resolve(ed, s, &fields)) return 0.0f;
    return load(s, fields.read);
}
