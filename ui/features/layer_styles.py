"""Estilos de camada (especificacao/23): diálogo com prévia, copiar/colar, limpar e rasterizar.

O motor desenha e valida; aqui ficam o diálogo, os menus e a área de transferência
de estilo, que vive só nesta janela.
"""

from ui import native
from ui.dialogs.layer_style import LABELS, ORDER, LayerStyleDialog
from ui.translations import tr_name


def _active(state):
    doc = state.get("doc")
    return doc["layers"][doc["active"]] if doc else None


def _styleable(state):
    """Camada ativa que aceita estilo: não é ajuste e não está bloqueada."""
    layer = _active(state)
    return bool(layer and layer.get("kind", 0) != native.KIND_ADJUSTMENT
                and not layer.get("effective_locked", layer["locked"]))


def _styled(state):
    layer = _active(state)
    return _styleable(state) and bool(layer.get("style"))


def install(window):
    engine = window.engine
    clipboard = {"style": None}

    def edit(start=None):
        if not window._resolve_transform():
            return
        state = engine.state()
        index = state["doc"]["active"]
        layer = state["doc"]["layers"][index]
        style, _ = engine.layer_style(index)
        if style is None:
            return
        if start is not None:  # pela entrada do efeito: já liga ele
            style["effects"][start]["enabled"] = True

        def preview(current):
            engine.preview_layer_style(index, current)
            window.refresh()

        dialog = LayerStyleDialog(window, style, engine.style_defaults(), state.get("blends", []),
                                  on_change=preview, start=start, layer_name=tr_name(layer["name"]))
        window.layer_style_dialog = dialog  # testes e automação
        try:
            if start is not None:
                dialog.flush()  # o efeito escolhido aparece já ligado
            accepted = bool(dialog.exec())
            if accepted:
                dialog.flush()
            engine.end_layer_style(accepted)
        except Exception:
            engine.end_layer_style(False)
            raise
        finally:
            window.layer_style_dialog = None
            dialog.deleteLater()
        window.refresh()

    def run(operation):
        if window._resolve_transform():
            operation()
            window.refresh()

    def copy_style():
        style, has_style = engine.layer_style(window.data["doc"]["active"])
        if has_style:
            clipboard["style"] = style
            window.refresh()  # Colar estilo passa a valer

    def paste_style():
        if clipboard["style"] is not None:
            run(lambda: engine.set_layer_style(window.data["doc"]["active"], clipboard["style"]))

    menu = "Camada/Estilo de camada"  # caminho de menu: chave, não texto de tela
    window.add_action(menu, "layer_style.edit", "Opções de estilo…", edit, enabled=_styleable)
    for position, kind in enumerate(ORDER):
        window.add_action(menu, "layer_style." + kind, LABELS[kind] + "…",
                          lambda kind=kind: edit(kind), enabled=_styleable, separator=position == 0)
    window.add_action(menu, "layer_style.copy", "Copiar estilo", copy_style, enabled=_styled, separator=True)
    window.add_action(menu, "layer_style.paste", "Colar estilo", paste_style,
                      enabled=lambda state: _styleable(state) and clipboard["style"] is not None)
    window.add_action(menu, "layer_style.clear", "Limpar estilo",
                      lambda: run(lambda: engine.set_layer_style(window.data["doc"]["active"], None)),
                      enabled=_styled)
    window.add_action(menu, "layer_style.bake", "Rasterizar estilo",
                      lambda: run(lambda: engine.bake_layer_style(window.data["doc"]["active"])),
                      enabled=lambda state: _styled(state) and _active(state).get("kind", 0) != native.KIND_GROUP)
    window.layer_style_dialog = None
    window.open_layer_style = edit  # painel de camadas e testes
