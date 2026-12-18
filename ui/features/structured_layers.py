"""Grupos e camadas de ajuste: ações desktop sobre transações nativas."""

from PySide6.QtWidgets import QInputDialog, QMenu
from ui.translations import tr, tr_name


def _active(state):
    doc = state.get("doc")
    return doc["layers"][doc["active"]] if doc else None


def _editable(state):
    layer = _active(state)
    return bool(layer and not layer.get("effective_locked", layer["locked"]))


def _is_group(state):
    layer = _active(state)
    return bool(layer and layer.get("kind", 0) == 1)


def _is_adjustment(state):
    layer = _active(state)
    return bool(layer and layer.get("kind", 0) == 2 and _editable(state))


def destination_groups(state):
    """Destinos válidos, sem a própria camada nem descendentes dela."""
    doc = state.get("doc")
    if not doc:
        return []
    layers = doc["layers"]
    active = layers[doc["active"]]
    by_id = {layer["id"]: layer for layer in layers}
    destinations = []
    for index, layer in enumerate(layers):
        if layer.get("kind", 0) != 1 or layer.get("effective_locked", layer["locked"]):
            continue
        if layer["id"] in (active["id"], active.get("parent_id", 0)):
            continue
        ancestor = layer.get("parent_id", 0)
        while ancestor in by_id and ancestor != active["id"]:
            ancestor = by_id[ancestor].get("parent_id", 0)
        if ancestor != active["id"]:
            destinations.append((index, layer))
    return destinations


def install(window):
    def group(operation, target=-1):
        window.engine.call("group", operation, target)
        window.refresh()

    def move_into_group():
        choices = destination_groups(window.data)
        if not choices:
            return
        labels = [tr("{nome} — camada {n}").format(nome=tr_name(layer["name"]), n=index + 1)
                  for index, layer in choices]
        label, accepted = QInputDialog.getItem(
            window, tr("Mover para grupo"), tr("Grupo de destino:"), labels, 0, False
        )
        if accepted:
            group(2, choices[labels.index(label)][0])

    def adjustment(kind=-1, editing=False):
        # O motor abre o mesmo diálogo de efeitos e controla o snapshot original.
        # Confirmar grava um estado; cancelar restaura camadas, pixels e histórico.
        window.engine.call("adjustment_begin", kind, int(editing))
        window.refresh()

    group_action = window.add_action(
        "Camada", "group.create", "Agrupar camada", lambda: group(0),
        shortcut="Ctrl+G", enabled=_editable, separator=True,
    )
    window.add_action(
        "Camada", "group.ungroup", "Desagrupar", lambda: group(1),
        shortcut="Ctrl+Shift+G", enabled=lambda state: _is_group(state) and _editable(state),
    )
    window.add_action(
        "Camada", "group.move_into", "Mover para grupo…", move_into_group,
        enabled=lambda state: _editable(state) and bool(destination_groups(state)),
    )
    window.add_action(
        "Camada", "group.move_out", "Retirar do grupo", lambda: group(3),
        enabled=lambda state: _editable(state) and bool(_active(state).get("parent_id", 0)),
    )
    window.add_action(
        "Camada", "adjustment.edit", "Editar camada de ajuste…",
        lambda: adjustment(editing=True), enabled=_is_adjustment, separator=True,
    )
    new_adjustment_menu = "Camada/Nova camada de ajuste"
    for effect in window.engine.catalog():
        if effect["group"] != 0:
            continue
        window.add_action(
            new_adjustment_menu, "adjustment.new." + effect["id"], effect["label"],
            lambda kind=effect["kind"]: adjustment(kind),
            enabled=lambda state: bool(state.get("doc")),
            separator=bool(effect["section"]),
        )

    def edit_layer(index):
        window.engine.call("layer", index, 0, 0, None)
        if window.engine.state()["doc"]["layers"][index].get("kind", 0) == 2:
            adjustment(editing=True)  # camadas de preenchimento têm o próprio fluxo (layers_compose)
        else:
            window.refresh()

    def context_menu(index, position):
        doc = window.data.get("doc")
        if not doc or not 0 <= index < len(doc["layers"]):
            return
        layer = doc["layers"][index]
        menu = QMenu(window)
        rename = menu.addAction(tr("Renomear…"))
        rename.triggered.connect(
            lambda: window.studio.layerRenameRequested.emit(index, layer["name"])
        )
        if layer.get("kind", 0) == 1:
            toggle = menu.addAction(tr("Recolher/expandir grupo"))
            toggle.triggered.connect(lambda: window.studio.toggle_group(index))
        if layer.get("kind", 0) == 2:
            menu.addAction(window.actions["adjustment.edit"])
        elif "layer_style.edit" in window.actions:  # estilos (layer_styles) instalam depois deste fluxo
            menu.addAction(window.actions["layer_style.edit"])
            if layer.get("style"):
                menu.addAction(window.actions["layer_style.clear"])
        if layer.get("kind", 0) == 0 and "smart.convert" in window.actions:  # objeto inteligente (especificacao/32)
            menu.addSeparator()
            keys = ("smart.replace", "smart.export", "layer.rasterize") if layer.get("smart") else ("smart.convert",)
            for key in keys:
                menu.addAction(window.actions[key])
        menu.addSeparator()
        for key in ("group.create", "group.ungroup", "group.move_into", "group.move_out"):
            menu.addAction(window.actions[key])
        menu.addSeparator()
        submenu = menu.addMenu(tr("Nova camada de ajuste"))
        for action in window.editor_menu.menus[new_adjustment_menu].actions():
            submenu.addAction(action)
        menu.exec(position)

    window.studio.layerEditRequested.connect(edit_layer)
    window.studio.layerContextRequested.connect(context_menu)
    window.studio.add_structure_controls(
        group_action, window.editor_menu.menus[new_adjustment_menu]
    )
