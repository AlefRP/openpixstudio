"""Preencher e escalar pelo conteúdo (especificacao/24); os algoritmos ficam no C."""

from ui.dialogs.content_aware import ContentScaleDialog


def _active(state):
    doc = state.get("doc")
    return doc["layers"][doc["active"]] if doc else None


def paintable(state):
    """Camada de pixels comum, sem bloqueio, texto nem objeto inteligente (também vale para o Liquefazer)."""
    layer = _active(state)
    return bool(layer and layer.get("kind", 0) == 0 and not layer.get("effective_locked", layer["locked"])
                and not layer.get("generated") and not layer.get("smart"))


def install(window):
    engine = window.engine

    def fill():
        if window._resolve_transform():
            engine.content_fill()
            window.refresh()

    def scale():
        if not window._resolve_transform():
            return
        state = engine.state()
        index = state["doc"]["active"]
        bounds = engine.layer_content_bounds(index)
        if bounds is None:
            window.refresh()
            return
        dialog = ContentScaleDialog(window, bounds[2:], has_selection=bool(state["doc"]["selection"]))
        window.content_scale_dialog = dialog  # testes
        try:
            if dialog.exec():
                engine.content_scale(*dialog.values())
        finally:
            window.content_scale_dialog = None
            dialog.deleteLater()
        window.refresh()

    window.add_action("Editar", "edit.content_fill", "Preencher sensível ao conteúdo", fill,
                      enabled=lambda state: paintable(state) and bool(state["doc"]["selection"]), separator=True)
    window.add_action("Editar", "edit.content_scale", "Escala sensível ao conteúdo…", scale,
                      shortcut="Ctrl+Alt+Shift+C",
                      enabled=lambda state: paintable(state) and not _active(state).get("mask"))
    window.content_scale_dialog = None
