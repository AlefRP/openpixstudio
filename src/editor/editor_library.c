/*
 * editor_library.c — origem do pincel do histórico e as bibliotecas de pontas
 * amostradas e de padrões (especificacao/19).
 *
 * As bibliotecas pertencem ao editor, não ao documento: valem para todos os
 * documentos abertos. A interface grava e recarrega os arquivos delas.
 */
#include "core/px_composite.h"
#include "editor/editor.h"

#include <stdio.h>
#include <string.h>

#define TIP_MAX_SIDE 512      /* px: lado maior de uma ponta amostrada */
#define PATTERN_MAX_SIDE 2048 /* px: lado maior de um padrão */

bool editor_set_history_source(Editor *ed, int index) {
    Session *s = editor_session(ed);
    if (!s || index < 0 || index >= s->history.count) return false;
    s->history_source = s->history.entries[index].serial;
    return true;
}

/* Retângulo da seleção dentro da tela; sem seleção, a tela inteira. */
static PxRect source_area(const PxDocument *d) {
    PxRect area = px_rect(0, 0, d->width, d->height), bounds;
    if (d->selection && px_mask_bounds(d->selection, &bounds)) area = px_rect_intersect(area, bounds);
    return area;
}

int editor_tip_add(Editor *ed, PxMask *tip) {
    if (!tip || tip->width < 1 || tip->height < 1 || ed->tip_count >= EDITOR_MAX_TIPS) return 0;
    ed->tips[ed->tip_count++] = px_mask_retain(tip);
    return ed->tip_count;
}

bool editor_tip_remove(Editor *ed, int number) {
    if (number < 1 || number > ed->tip_count) return false;
    px_mask_release(ed->tips[number - 1]);
    memmove(&ed->tips[number - 1], &ed->tips[number], (size_t)(ed->tip_count - number) * sizeof ed->tips[0]);
    ed->tips[--ed->tip_count] = NULL;
    for (int t = 0; t < TOOL_COUNT; ++t) {
        PxBrush *b = editor_brush(ed, (ToolId)t);
        if (!b) continue;
        if (b->tip == number) b->tip = 0;
        else if (b->tip > number) b->tip--;
    }
    return true;
}

PxMask *editor_tip_for(const Editor *ed, const PxBrush *brush) {
    if (!brush || brush->tip < 1 || brush->tip > ed->tip_count) return NULL;
    return ed->tips[brush->tip - 1];
}

int editor_define_tip(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return 0;
    if (ed->tip_count >= EDITOR_MAX_TIPS) {
        editor_status(ed, "A biblioteca já tem %d pontas; remova alguma antes.", EDITOR_MAX_TIPS);
        return 0;
    }
    PxRaster *visible = px_composite(s->doc);
    PxMask *tip = px_tip_from_raster(visible, source_area(s->doc), s->doc->selection, TIP_MAX_SIDE);
    px_raster_release(visible);
    if (!tip) {
        editor_status(ed, "A área não tem tinta: a ponta usa os pixels escuros e opacos.");
        return 0;
    }
    int number = editor_tip_add(ed, tip);
    PxBrush *brush = editor_brush(ed, ed->tool);
    (brush ? brush : &ed->ts.brush)->tip = number;
    editor_status(ed, "Ponta %d definida (%d × %d px).", number, tip->width, tip->height);
    px_mask_release(tip);
    return number;
}

int editor_pattern_add(Editor *ed, PxRaster *pattern, const char *name) {
    if (!pattern || pattern->width < 1 || pattern->height < 1 || pattern->width > PATTERN_MAX_SIDE ||
        pattern->height > PATTERN_MAX_SIDE || ed->pattern_count >= EDITOR_MAX_PATTERNS)
        return -1;
    int index = ed->pattern_count++;
    ed->patterns[index] = px_raster_retain(pattern);
    if (name && *name) px_strlcpy(ed->pattern_names[index], name, EDITOR_PATTERN_NAME_MAX);
    else snprintf(ed->pattern_names[index], EDITOR_PATTERN_NAME_MAX, "Padrão %d", index + 1);
    return index;
}

bool editor_pattern_remove(Editor *ed, int index) {
    if (index < 0 || index >= ed->pattern_count) return false;
    px_raster_release(ed->patterns[index]);
    const int after = ed->pattern_count - index - 1;
    memmove(&ed->patterns[index], &ed->patterns[index + 1], (size_t)after * sizeof ed->patterns[0]);
    memmove(ed->pattern_names[index], ed->pattern_names[index + 1], (size_t)after * EDITOR_PATTERN_NAME_MAX);
    ed->patterns[--ed->pattern_count] = NULL;
    if (ed->ts.pattern > index || ed->ts.pattern >= ed->pattern_count) ed->ts.pattern = px_maxi(0, ed->ts.pattern - 1);
    return true;
}

PxRaster *editor_pattern(const Editor *ed) {
    if (ed->pattern_count < 1) return NULL;
    return ed->patterns[px_clampi(ed->ts.pattern, 0, ed->pattern_count - 1)];
}

int editor_define_pattern(Editor *ed, const char *name) {
    Session *s = editor_session(ed);
    if (!s) return -1;
    if (ed->pattern_count >= EDITOR_MAX_PATTERNS) {
        editor_status(ed, "A biblioteca já tem %d padrões; remova algum antes.", EDITOR_MAX_PATTERNS);
        return -1;
    }
    PxRect area = source_area(s->doc);
    if (px_rect_is_empty(area)) return -1;
    if (area.w > PATTERN_MAX_SIDE || area.h > PATTERN_MAX_SIDE) {
        editor_status(ed, "O padrão pode ter até %d px de lado; selecione uma área menor.", PATTERN_MAX_SIDE);
        return -1;
    }
    PxRaster *visible = px_composite(s->doc);
    PxRaster *pattern = px_raster_crop(visible, area);
    px_raster_release(visible);
    int index = editor_pattern_add(ed, pattern, name);
    px_raster_release(pattern);
    if (index >= 0) {
        ed->ts.pattern = index;
        editor_status(ed, "\"%s\" definido (%d × %d px).", ed->pattern_names[index], area.w, area.h);
    }
    return index;
}
