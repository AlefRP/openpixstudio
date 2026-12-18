/* editor.c — ciclo de vida, documentos abertos, mensagens e hospedeiro. */
#include "editor/editor.h"
#include "editor/preview.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void default_tool_settings(ToolSettings *ts) {
    memset(ts, 0, sizeof *ts);
    ts->fg = px_rgba(0, 0, 0, 255);
    ts->bg = px_rgba(255, 255, 255, 255);
    px_brush_init(&ts->brush, 20.0f, 0.8f);
    px_brush_init(&ts->pencil, 1.0f, 1.0f);
    px_brush_init(&ts->eraser, 30.0f, 0.6f);
    px_brush_init(&ts->clone, 30.0f, 0.6f);
    px_brush_init(&ts->spot_heal, 30.0f, 0.8f);
    px_brush_init(&ts->heal, 30.0f, 0.8f);
    PxBrush *retouch[] = {&ts->dodge, &ts->burn, &ts->sponge, &ts->blur, &ts->sharpen, &ts->smudge};
    for (size_t i = 0; i < sizeof retouch / sizeof retouch[0]; ++i) {
        px_brush_init(retouch[i], 40.0f, 0.5f);
        retouch[i]->opacity = 0.5f;
    }
    ts->tone_range = PX_TONE_MIDTONES;
    ts->selection_mode = PX_SEL_REPLACE;
    ts->wand_tolerance = 32;
    ts->wand_contiguous = true;
    ts->bucket_tolerance = 32;
    ts->bucket_contiguous = true;
    ts->bucket_opacity = 1.0f;
    ts->gradient_kind = PX_GRADIENT_LINEAR;
    ts->gradient_opacity = 1.0f;
    ts->shape_opacity = 1.0f;
    ts->line_width = 4.0f;
    ts->shape_new_layer = true;
    ts->shape_vector = true;
    ts->corner_radius = 0.0f;
    ts->polygon_sides = 5;
    ts->polygon_star = 0.0f;
    /* leva 3b (especificacao/19) */
    px_brush_init(&ts->history, 30.0f, 0.6f);
    px_brush_init(&ts->bg_eraser, 40.0f, 0.8f);
    px_brush_init(&ts->color_replace, 30.0f, 0.8f);
    px_brush_init(&ts->quick_select, 30.0f, 1.0f);
    px_brush_init(&ts->pattern_stamp, 30.0f, 0.6f);
    ts->bg_tolerance = 50;
    ts->bg_contiguous = true;
    ts->replace_tolerance = 60;
    ts->replace_contiguous = true;
    ts->magic_tolerance = 32;
    ts->magic_contiguous = true;
    ts->magic_opacity = 1.0f;
    ts->red_eye_pupil = 0.5f;
    ts->red_eye_darken = 0.5f;
    ts->lasso_width = 10.0f;
    ts->lasso_contrast = 0.1f;
    ts->lasso_frequency = 57;
    ts->pattern_aligned = true;
}

void editor_init(Editor *ed, const EditorHost *host) {
    memset(ed, 0, sizeof *ed);
    if (host) ed->host = *host;
    ed->active = -1;
    ed->next_session_id = 1;
    ed->tool = TOOL_BRUSH;
    ed->pointer_pressure = 1.0f;
    ed->close_index = -1;
    default_tool_settings(&ed->ts);
    for (int t = 0; t < TOOL_COUNT; ++t) {
        size_t size = tool_info((ToolId)t)->ops->state_size;
        ed->tool_state[t] = size ? px_calloc(1, size) : NULL;
    }
    for (int k = 0; k < PX_FX_COUNT; ++k) px_effect_init(&ed->last_fx[k], (PxEffectKind)k);
    ed->prefs.theme = THEME_DARK;
    ed->prefs.show_panels = true;
    ed->prefs.jpeg_quality = 90;
    ed->prefs.snap = true;
    ed->prefs.snap_guides = true;
    ed->prefs.snap_bounds = true;
    ed->prefs.snap_grid = false; /* só vale com a grade à mostra */
    ed->prefs.grid_step = 32;
}

void editor_free(Editor *ed) {
    editor_cancel_gesture(ed);
    preview_cancel(ed);
    if (ed->liquify.active) { /* Liquefazer aberto ao fechar o editor */
        px_raster_release(ed->liquify.source);
        px_raster_release(ed->liquify.preview);
        px_liquify_free(ed->liquify.field);
        ed->liquify.active = false;
    }
    px_mask_release(ed->refine_preview.original); /* diálogo de refinar aberto ao fechar o editor */
    ed->refine_preview.original = NULL;
    ed->refine_preview.active = false;
    while (ed->session_count) editor_close(ed, ed->session_count - 1, true);
    px_raster_release(ed->clipboard);
    px_lut_release(ed->lut);
    for (int i = 0; i < ed->tip_count; ++i) px_mask_release(ed->tips[i]);
    for (int i = 0; i < ed->pattern_count; ++i) px_raster_release(ed->patterns[i]);
    for (int t = 0; t < TOOL_COUNT; ++t) {
        const ToolOps *ops = tool_info((ToolId)t)->ops;
        if (ops->destroy && ed->tool_state[t]) ops->destroy(ed->tool_state[t]);
        free(ed->tool_state[t]);
    }
    memset(ed, 0, sizeof *ed);
}

void editor_set_viewport(Editor *ed, float width, float height) {
    ed->viewport_w = width;
    ed->viewport_h = height;
}

void editor_update(Editor *ed) {
    Session *s = editor_session(ed);
    if (s && s->fit_pending && ed->viewport_w > 64 && ed->viewport_h > 64) {
        view_fit(&s->view, ed->viewport_w, ed->viewport_h, s->doc->width, s->doc->height, 24.0f, true);
        s->fit_pending = false;
    }
}

/* ---------------------------------------------------------------------------
 * Documentos
 * ------------------------------------------------------------------------- */

Session *editor_session(const Editor *ed) {
    return (ed->active >= 0 && ed->active < ed->session_count) ? ed->sessions[ed->active] : NULL;
}

void editor_add_session(Editor *ed, PxDocument *doc, const char *path, const char *name, const char *label) {
    if (ed->session_count >= EDITOR_MAX_SESSIONS) {
        px_doc_free(doc);
        editor_message(ed, "Limite de %d documentos abertos.", EDITOR_MAX_SESSIONS);
        return;
    }
    ed->sessions[ed->session_count++] = session_new(ed->next_session_id++, doc, path, name, label);
    editor_activate(ed, ed->session_count - 1);
}

void editor_activate(Editor *ed, int index) {
    if (index < 0 || index >= ed->session_count || index == ed->active) return;
    editor_cancel_gesture(ed);
    editor_tool_reset(ed);
    preview_cancel(ed);
    ed->crop.active = false;
    ed->last_paint_valid = false;
    ed->active = index;
}

bool editor_close(Editor *ed, int index, bool force) {
    if (index < 0 || index >= ed->session_count) return false;
    Session *s = ed->sessions[index];
    if (!force && session_is_modified(s)) {
        editor_activate(ed, index);
        ed->close_index = index;
        editor_host_dialog(ed, ED_DIALOG_CONFIRM_CLOSE);
        return false;
    }
    if (index == ed->active) {
        editor_cancel_gesture(ed);
        editor_tool_reset(ed);
        preview_cancel(ed);
        ed->crop.active = false;
    }
    session_free(s);
    memmove(&ed->sessions[index], &ed->sessions[index + 1],
            (size_t)(ed->session_count - index - 1) * sizeof(Session *));
    ed->session_count--;
    if (ed->active >= ed->session_count) ed->active = ed->session_count - 1;
    else if (index < ed->active) ed->active--;
    ed->close_index = -1;
    return true;
}

int editor_modified_count(const Editor *ed) {
    int n = 0;
    for (int i = 0; i < ed->session_count; ++i) n += session_is_modified(ed->sessions[i]);
    return n;
}

/* ---------------------------------------------------------------------------
 * Mensagens, ferramentas
 * ------------------------------------------------------------------------- */

/* Guarda o formato e cada argumento já convertido, para a interface montar a
 * mensagem no idioma dela (veja EditorMessageParts). Só %s, %d e %.0f, que são
 * os especificadores das mensagens; diante de qualquer outro, ou de argumentos
 * demais, devolve -1 em `count` e a interface usa o texto já montado. Consome
 * `ap`, então quem chama passa uma cópia. */
static void capture_parts(EditorMessageParts *parts, const char *fmt, va_list ap) {
    snprintf(parts->format, sizeof parts->format, "%s", fmt);
    parts->count = 0;
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') continue;
        p++;
        if (*p == '%') continue; /* %% é um por cento, não um argumento */
        char spec[8] = "%";
        size_t len = 1;
        while (*p && strchr(".0123456789", *p) && len + 2 < sizeof spec) spec[len++] = *p++;
        if (!*p || len + 2 > sizeof spec || parts->count >= EDITOR_MSG_ARGS) {
            parts->count = -1;
            return;
        }
        spec[len++] = *p;
        spec[len] = 0;
        char *slot = parts->args[parts->count];
        switch (*p) {
        case 's': snprintf(slot, EDITOR_MSG_ARG_MAX, spec, va_arg(ap, const char *)); break;
        case 'd': snprintf(slot, EDITOR_MSG_ARG_MAX, spec, va_arg(ap, int)); break;
        case 'f': snprintf(slot, EDITOR_MSG_ARG_MAX, spec, va_arg(ap, double)); break;
        default: parts->count = -1; return;
        }
        parts->count++;
    }
}

void editor_status(Editor *ed, const char *fmt, ...) {
    va_list ap, copy;
    va_start(ap, fmt);
    va_copy(copy, ap);
    vsnprintf(ed->status, sizeof ed->status, fmt, ap);
    va_end(ap);
    capture_parts(&ed->status_parts, fmt, copy);
    va_end(copy);
    ed->status_seq++;
}

void editor_message(Editor *ed, const char *fmt, ...) {
    va_list ap, copy;
    va_start(ap, fmt);
    va_copy(copy, ap);
    vsnprintf(ed->message, sizeof ed->message, fmt, ap);
    va_end(ap);
    capture_parts(&ed->message_parts, fmt, copy);
    va_end(copy);
    editor_host_dialog(ed, ED_DIALOG_MESSAGE);
}

bool editor_require_movable(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s) return false;
    const PxLayer *l = px_doc_active_layer(s->doc);
    if (px_doc_layer_locked(s->doc, s->doc->active)) {
        editor_status(ed, "A camada \"%s\" está bloqueada.", l->name);
        return false;
    }
    if (l->kind != PX_LAYER_RASTER) {
        static const char *kinds[] = {"de pixels", "um grupo", "uma camada de ajuste", "uma camada de preenchimento"};
        editor_status(ed, "\"%s\" é %s: não tem pixels para mover.", l->name, kinds[l->kind <= PX_LAYER_KIND_LAST ? l->kind : 0]);
        return false;
    }
    return true;
}

bool editor_require_unlocked(Editor *ed) {
    Session *s = editor_session(ed);
    if (!s || !editor_require_movable(ed)) return false;
    const PxLayer *l = px_doc_active_layer(s->doc);
    if (l->source) { /* camada gerada: os pixels vêm do texto, não se pinta por cima */
        editor_status(ed, "\"%s\" é uma camada de texto: use Camada → Rasterizar para editar os pixels.", l->name);
        return false;
    }
    if (l->smart) { /* objeto inteligente: os pixels são gerados do original */
        editor_status(ed, "\"%s\" é um objeto inteligente: use Camada → Rasterizar para editar os pixels.", l->name);
        return false;
    }
    return true;
}

void editor_tool_reset(Editor *ed) {
    const ToolOps *ops = tool_info(ed->tool)->ops;
    if (ops->deactivate && ed->tool_state[ed->tool]) ops->deactivate(ed, ed->tool_state[ed->tool]);
}

void editor_set_tool(Editor *ed, ToolId tool) {
    if (ed->dragging || (unsigned)tool >= TOOL_COUNT) return;
    if (tool != ed->tool) editor_tool_reset(ed);
    ed->tool = tool;
}

PxBrush *editor_brush(Editor *ed, ToolId tool) {
    switch (tool) {
    case TOOL_BRUSH: return &ed->ts.brush;
    case TOOL_PENCIL: return &ed->ts.pencil;
    case TOOL_ERASER: return &ed->ts.eraser;
    case TOOL_CLONE: return &ed->ts.clone;
    case TOOL_SPOT_HEAL: return &ed->ts.spot_heal;
    case TOOL_HEAL: return &ed->ts.heal;
    case TOOL_DODGE: return &ed->ts.dodge;
    case TOOL_BURN: return &ed->ts.burn;
    case TOOL_SPONGE: return &ed->ts.sponge;
    case TOOL_BLUR: return &ed->ts.blur;
    case TOOL_SHARPEN: return &ed->ts.sharpen;
    case TOOL_SMUDGE: return &ed->ts.smudge;
    case TOOL_HISTORY_BRUSH: return &ed->ts.history;
    case TOOL_BG_ERASER: return &ed->ts.bg_eraser;
    case TOOL_COLOR_REPLACE: return &ed->ts.color_replace;
    case TOOL_QUICK_SELECT: return &ed->ts.quick_select;
    case TOOL_PATTERN_STAMP: return &ed->ts.pattern_stamp;
    default: return NULL;
    }
}

/* ---------------------------------------------------------------------------
 * Hospedeiro
 * ------------------------------------------------------------------------- */

bool editor_host_choose_file(Editor *ed, EdFileKind kind, const char *suggested, char *out, size_t out_size) {
    return ed->host.choose_file && ed->host.choose_file(ed->host.user, kind, suggested, out, out_size);
}

void editor_host_dialog(Editor *ed, EdDialog dialog) {
    if (ed->host.show_dialog) ed->host.show_dialog(ed->host.user, dialog);
}

void editor_host_preferences_changed(Editor *ed) {
    if (ed->host.preferences_changed) ed->host.preferences_changed(ed->host.user);
}

void editor_host_quit(Editor *ed) {
    if (ed->host.quit) ed->host.quit(ed->host.user);
}
