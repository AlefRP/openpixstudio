"""Máscara de recorte e camadas de preenchimento (especificacao/17); o motor compõe e gera os pixels."""

from ui import native
from ui.dialogs.fill_layer import FillLayerDialog


def _active(state):
    doc = state.get("doc")
    return doc["layers"][doc["active"]] if doc else None


def _unlocked(state):
    layer = _active(state)
    return bool(layer and not layer.get("effective_locked", layer["locked"]))


def _can_clip(state):
    layer = _active(state)
    return _unlocked(state) and state["doc"]["active"] > 0 and not layer.get("clipped")


def _is_clipped(state):
    layer = _active(state)
    return bool(layer and layer.get("clipped") and _unlocked(state))


def _is_fill(state):
    layer = _active(state)
    return bool(layer and layer.get("kind") == native.KIND_FILL)


def install(window):
    engine = window.engine

    def run(operation):
        if window._resolve_transform():
            operation()
            window.refresh()

    def set_clipped(clipped):
        run(lambda: engine.call("layer_clip", window.data["doc"]["active"], int(clipped)))

    def fill_dialog(spec, index):
        libraries = getattr(window, "libraries", None)
        state = window.data
        dialog = FillLayerDialog(window, spec, editing=index >= 0, light=window.light,
                                 patterns=state.get("library", {}).get("patterns", []),
                                 pattern_icon=libraries.pattern_icon if libraries else None,
                                 fg=state.get("fg", (0, 0, 0)), bg=state.get("bg", (255, 255, 255)))
        try:
            if dialog.exec():
                engine.set_fill_layer(index, dialog.spec())
        finally:
            dialog.deleteLater()

    def new_fill(kind):
        if window._resolve_transform():
            fill_dialog(engine.fill_default(kind), -1)
            window.refresh()

    def edit_fill(index=None):
        doc = window.data.get("doc")
        index = doc["active"] if index is None else index
        layer = doc["layers"][index] if doc and 0 <= index < len(doc["layers"]) else None
        if layer and layer.get("kind") == native.KIND_FILL and window._resolve_transform():
            fill_dialog(layer["fill"], index)
            window.refresh()

    window.add_action("Camada", "layer.clip", "Criar máscara de recorte", lambda: set_clipped(True),
                      shortcut="Ctrl+Alt+G", enabled=_can_clip, separator=True)
    window.add_action("Camada", "layer.unclip", "Liberar máscara de recorte", lambda: set_clipped(False),
                      enabled=_is_clipped)
    menu = "Camada/Nova camada de preenchimento"  # caminho de menu: chave, não texto de tela
    window.add_action(menu, "fill.new_solid", "Cor sólida…", lambda: new_fill(native.FILL_SOLID),
                      enabled=lambda state: "doc" in state)
    window.add_action(menu, "fill.new_gradient", "Degradê…", lambda: new_fill(native.FILL_GRADIENT),
                      enabled=lambda state: "doc" in state)
    window.add_action(menu, "fill.new_pattern", "Padrão…", lambda: new_fill(native.FILL_PATTERN),
                      enabled=lambda state: "doc" in state and bool(state.get("library", {}).get("patterns")))
    window.add_action("Camada", "fill.edit", "Editar preenchimento…", edit_fill,
                      enabled=lambda state: _is_fill(state) and _unlocked(state))
    # duplo clique na camada: o painel pede edição; ajustes têm o próprio fluxo
    window.studio.layerEditRequested.connect(
        lambda index: edit_fill(index)
        if window.engine.state()["doc"]["layers"][index].get("kind") == native.KIND_FILL else None
    )
