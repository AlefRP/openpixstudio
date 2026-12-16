/*
 * editor_input.c — encaminha mouse e teclado: gestos vão para a ferramenta
 * ativa, teclas viram comandos (commands.h) ou trocam de ferramenta.
 */
#include "editor/commands.h"
#include "editor/edit_ops.h"
#include "editor/editor.h"

#include <math.h>

static PointerEvent make_event(const Editor *ed, const Session *s, float sx, float sy, EdButton button,
                               int mods) {
    PointerEvent e = {sx, sy, 0.0f, 0.0f, button, mods, ed->pointer_pressure};
    view_to_image(&s->view, sx, sy, &e.x, &e.y);
    return e;
}

static const ToolOps *drag_ops(const Editor *ed) { return tool_info(ed->drag_tool)->ops; }

void editor_pointer_press(Editor *ed, float sx, float sy, EdButton button, int mods) {
    Session *s = editor_session(ed);
    if (!s || ed->modal || ed->dragging) return;
    ToolId tool = ed->tool;
    if (button == ED_BUTTON_MIDDLE || (button == ED_BUTTON_PRIMARY && ed->space_held))
        tool = TOOL_HAND; /* navegação temporária */
    else if (button != ED_BUTTON_PRIMARY)
        return;

    PointerEvent e = make_event(ed, s, sx, sy, button, mods);
    ed->drag_tool = tool;
    ed->drag_button = button;
    ed->dragging = true; /* a ferramenta pode consultar drag_tool durante o press */
    if (!tool_info(tool)->ops->press(ed, ed->tool_state[tool], &e)) ed->dragging = false;
}

void editor_pointer_move(Editor *ed, float sx, float sy, int mods, bool inside) {
    Session *s = editor_session(ed);
    ed->hovering = s && inside && !ed->modal;
    if (!s) return;
    PointerEvent e = make_event(ed, s, sx, sy, ed->drag_button, mods);
    ed->hover_x = e.x;
    ed->hover_y = e.y;
    if (ed->dragging && drag_ops(ed)->drag) drag_ops(ed)->drag(ed, ed->tool_state[ed->drag_tool], &e);
    const ToolOps *ops = tool_info(ed->tool)->ops;
    if (!ed->dragging && ed->hovering && ops->hover) ops->hover(ed, ed->tool_state[ed->tool], &e);
}

void editor_pointer_release(Editor *ed, float sx, float sy, EdButton button, int mods) {
    Session *s = editor_session(ed);
    if (!s || !ed->dragging || button != ed->drag_button) return;
    PointerEvent e = make_event(ed, s, sx, sy, button, mods);
    if (drag_ops(ed)->release) drag_ops(ed)->release(ed, ed->tool_state[ed->drag_tool], &e);
    ed->dragging = false;
}

void editor_cancel_gesture(Editor *ed) {
    if (!ed->dragging) return;
    if (editor_session(ed) && drag_ops(ed)->cancel) drag_ops(ed)->cancel(ed, ed->tool_state[ed->drag_tool]);
    ed->dragging = false;
}

void editor_scroll(Editor *ed, float sx, float sy, float amount) {
    Session *s = editor_session(ed);
    if (!s || ed->modal || amount == 0.0f) return;
    view_zoom_step(&s->view, amount > 0 ? 1 : -1, sx, sy);
}

void editor_set_space(Editor *ed, bool held) { ed->space_held = held; }

void editor_set_pressure(Editor *ed, float pressure) {
    ed->pointer_pressure = isfinite(pressure) && pressure >= 0.0f && pressure <= 1.0f ? pressure : 1.0f;
}

bool editor_tool_key(Editor *ed, int key, int mods) {
    const ToolOps *ops = tool_info(ed->tool)->ops;
    return !ed->modal && ops->key && !ed->dragging && editor_session(ed) &&
           ops->key(ed, ed->tool_state[ed->tool], key, mods);
}

bool editor_key(Editor *ed, int key, int mods) {
    if (ed->modal) return false;
    /* A ferramenta ativa vê a tecla primeiro: Enter, Esc e Backspace mudam de
     * sentido enquanto um polígono está em construção. */
    if (editor_tool_key(ed, key, mods)) return true;
    CommandId cmd = command_for_key(key, mods);
    if (cmd != CMD_NONE) {
        command_run(ed, cmd);
        return true;
    }
    if ((mods & (ED_MOD_CTRL | ED_MOD_ALT)) || ed->dragging) return false;

    if (key >= 'A' && key <= 'Z') {
        int tool = tool_for_key((char)key, ed->tool);
        if (tool >= 0) {
            editor_set_tool(ed, (ToolId)tool);
            return true;
        }
    }
    switch (key) {
    case '[':
    case ']':
        edit_resize_brush(ed, key == '[' ? -1 : 1);
        return true;
    case 'D':
        edit_default_colors(ed);
        return true;
    case 'X':
        edit_swap_colors(ed);
        return true;
    case ED_KEY_LEFT:
    case ED_KEY_RIGHT:
    case ED_KEY_UP:
    case ED_KEY_DOWN: {
        if (ed->tool != TOOL_MOVE) return false;
        int step = (mods & ED_MOD_SHIFT) ? 10 : 1; /* setas movem a camada 1 px (Shift: 10 px) */
        int dx = key == ED_KEY_LEFT ? -step : key == ED_KEY_RIGHT ? step : 0;
        int dy = key == ED_KEY_UP ? -step : key == ED_KEY_DOWN ? step : 0;
        edit_nudge_layer(ed, dx, dy);
        return true;
    }
    default:
        return false;
    }
}

void editor_overlays(const Editor *ed, OverlayList *out) {
    out->count = 0;
    if (!editor_session(ed)) return;
    if (ed->crop.active)
        overlay_push(out, (Overlay){OVERLAY_CROP, (float)ed->crop.rect.x, (float)ed->crop.rect.y,
                                    (float)(ed->crop.rect.x + ed->crop.rect.w),
                                    (float)(ed->crop.rect.y + ed->crop.rect.h), NULL, 0});
    ToolId tool = ed->dragging ? ed->drag_tool : ed->tool;
    const ToolOps *ops = tool_info(tool)->ops;
    if (ops->overlay && !(ed->space_held && !ed->dragging)) ops->overlay(ed, ed->tool_state[tool], ed->dragging, out);
}

void editor_flush_pending(Editor *ed) {
    Session *s = editor_session(ed);
    if (ed->pending_label && s) session_commit(s, ed->pending_label);
    ed->pending_label = NULL;
}
