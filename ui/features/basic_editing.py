"""Menu flows for the first implementation batch; all algorithms stay in C."""

from ui import native
from ui.dialogs.basic_editing import ColorRangeDialog, FillDialog, TrimDialog
from ui.features.clipboard import ClipboardController
from ui.features.view_aids import ViewAids
from ui.translations import tr


def _active(state):
    doc = state.get("doc")
    return doc["layers"][doc["active"]] if doc else None


def _movable(state):
    layer = _active(state)
    return bool(layer and layer["kind"] == 0 and not layer["effective_locked"])


def _editable(state):
    """Pixels que se podem mudar: nem texto nem objeto inteligente (esses se rasterizam antes)."""
    return _movable(state) and not _active(state)["generated"] and not _active(state).get("smart")


def install(window):
    window.clipboard_controller = ClipboardController(window)
    window.stateRefreshed.connect(window.clipboard_controller.sync)
    window.view_aids = ViewAids(window)

    def run(name, *args):
        if window._resolve_transform():
            window.engine.call(name, *args)
            window.refresh()

    def dialog(factory, operation):
        if not window._resolve_transform():
            return
        widget = factory()
        try:
            if widget.exec():
                chosen = widget.operation() if hasattr(widget, "operation") else operation
                run(chosen, *widget.arguments())
        finally:
            widget.deleteLater()

    window.add_action("Editar", "edit.copy_merged", "Copiar mesclado",
                      lambda: window.clipboard_controller.copy(merged=True),
                      shortcut="Ctrl+Shift+C", enabled=lambda s: "doc" in s, separator=True)
    for stroke, key, label, shortcut in (
        (False, "fill", "Preencher…", "Shift+F5"),
        (True, "stroke", "Contornar seleção…", None),
    ):
        window.add_action("Editar", "edit." + key, label,
                          lambda st=stroke, op=key: dialog(lambda: FillDialog(
                              window, window.data, stroke=st,
                              pattern_icon=getattr(getattr(window, "libraries", None), "pattern_icon", None)), op),
                          shortcut=shortcut,
                          enabled=lambda s, st=stroke: _editable(s) and (not st or s["doc"]["selection"]))
    for key, label, operation, shortcut in (
        ("reselect", "Reselecionar", native.SELECT_RESELECT, "Ctrl+Shift+D"),
        ("grow", "Aumentar por cores", native.SELECT_GROW, None),
        ("similar", "Selecionar semelhante", native.SELECT_SIMILAR, None),
    ):
        window.add_action("Seleção", "selection." + key, label,
                          lambda op=operation: run("selection_command", op), shortcut=shortcut,
                          enabled=lambda s, op=operation: bool(s.get("doc", {}).get(
                              "can_reselect" if op == native.SELECT_RESELECT else "selection")))
    window.add_action("Seleção", "selection.color_range", "Intervalo de cores…",
                      lambda: dialog(lambda: ColorRangeDialog(window, window.engine, window.data), "select_color_range"),
                      enabled=lambda s: "doc" in s)
    for index, (key, label) in enumerate((
        ("left", "À esquerda"), ("hcenter", "Centro horizontal"), ("right", "À direita"),
        ("top", "Ao topo"), ("vcenter", "Centro vertical"), ("bottom", "À base"),
    )):
        window.add_action("Camada/Alinhar à seleção ou tela", "layer.align_" + key, label,
                          lambda i=index: run("layer_align", i), enabled=_movable)
    window.add_action("Imagem", "image.trim", "Aparar…",
                      lambda: dialog(lambda: TrimDialog(window), "trim"),
                      enabled=lambda s: "doc" in s, separator=True)
    window.add_action("Imagem", "image.reveal_all", "Revelar tudo",
                      lambda: run("reveal_all"), enabled=lambda s: "doc" in s)
