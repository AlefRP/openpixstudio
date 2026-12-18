"""Transformar camada, modificar a seleção, máscara de camada e mesclar visíveis.

Cada ação chama uma função do motor que valida, executa e grava um estado no
histórico; a interface só coleta os valores e atualiza a tela.
"""

import math

from PySide6.QtWidgets import (
    QCheckBox,
    QDialog,
    QDialogButtonBox,
    QDoubleSpinBox,
    QFormLayout,
    QInputDialog,
    QSpinBox,
    QVBoxLayout,
)

from ui.translations import tr
from ui import native
from ui.features.transform import (
    DISTORT, PERSPECTIVE, SKEW, CanvasTransform, can_transform, can_transform_selection,
)


def _has_doc(state):
    return "doc" in state


def _active(state):
    doc = state.get("doc")
    return doc["layers"][doc["active"]] if doc else None


def _has_selection(window):
    return lambda state: bool(state.get("doc", {}).get("selection"))


def _has_mask(state):
    layer = _active(state)
    return bool(layer and layer["mask"])


def _no_mask(state):
    layer = _active(state)
    return bool(layer and not layer["mask"])


def _is_generated(state):
    """Texto, preenchimento ou objeto inteligente: pixels gerados que se podem rasterizar."""
    layer = _active(state)
    return bool(layer and (layer["generated"] or layer.get("smart") or layer.get("kind") == native.KIND_FILL))


def transform_dialog(window):
    """Escala, rotação e deslocamento da camada ativa, confirmados de uma vez."""
    d = QDialog(window)
    d.setWindowTitle(tr("Transformar camada"))
    d.setMinimumWidth(340)
    layout = QVBoxLayout(d)
    form = QFormLayout()

    def percent():
        spin = QDoubleSpinBox()
        spin.setRange(1, 3200)
        spin.setValue(100)
        spin.setSuffix(" %")
        return spin

    width, height = percent(), percent()
    link = QCheckBox(tr("Manter proporções"))
    link.setChecked(True)
    width.valueChanged.connect(lambda v: link.isChecked() and height.setValue(v))
    height.valueChanged.connect(lambda v: link.isChecked() and width.setValue(v))
    angle = QDoubleSpinBox()
    angle.setRange(-360, 360)
    angle.setSuffix(" °")
    move_x, move_y = QSpinBox(), QSpinBox()
    for spin in (move_x, move_y):
        spin.setRange(-20000, 20000)
        spin.setSuffix(" px")
    form.addRow(tr("Largura"), width)
    form.addRow(tr("Altura"), height)
    form.addRow("", link)
    form.addRow(tr("Rotação (horária)"), angle)
    form.addRow(tr("Mover na horizontal"), move_x)
    form.addRow(tr("Mover na vertical"), move_y)
    layout.addLayout(form)
    buttons = QDialogButtonBox(
        QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel
    )
    buttons.button(QDialogButtonBox.StandardButton.Ok).setText(tr("Aplicar"))
    buttons.button(QDialogButtonBox.StandardButton.Ok).setObjectName("primary")
    buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
    buttons.accepted.connect(d.accept)
    buttons.rejected.connect(d.reject)
    layout.addWidget(buttons)
    if d.exec():
        sx, sy, turn, dx, dy = width.value() / 100, height.value() / 100, angle.value(), move_x.value(), move_y.value()
        doc = window.data["doc"]
        bounds = window.engine.layer_path_bounds(doc["active"]) if _active(window.data).get("shape") else None
        if bounds:  # forma: a caixa do caminho vira quatro cantos, sem reamostrar pixels
            window.engine.shape_transform(_box_corners(bounds, sx, sy, turn, dx, dy))
        else:
            window.engine.call("transform", sx, sy, turn, dx, dy)
        window.refresh()


def _box_corners(bounds, sx, sy, angle, dx, dy):
    """Cantos (sup. esq., sup. dir., inf. dir., inf. esq.) da caixa escalada em volta do centro,
    girada no sentido horário e deslocada."""
    x0, y0, x1, y1 = bounds
    cx, cy = (x0 + x1) / 2 + dx, (y0 + y1) / 2 + dy
    hw, hh = (x1 - x0) * sx / 2, (y1 - y0) * sy / 2
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return [(cx + x * c - y * s, cy + x * s + y * c) for x, y in ((-hw, -hh), (hw, -hh), (hw, hh), (-hw, hh))]


def _modify_selection(window, operation, title, label, default):
    value, ok = QInputDialog.getDouble(window, title, label, default, 0.1, 250.0, 1)
    if ok:
        window.engine.call("selection_modify", operation, value)
        window.refresh()


def install(window):
    engine = window.engine
    window.canvas.transform = CanvasTransform(window.canvas)

    def run(name, *args):
        engine.call(name, *args)
        window.refresh()

    window.add_action(
        "Camada", "layer.transform", "Transformação livre", window.canvas.transform.begin,
        shortcut="Ctrl+T", enabled=can_transform, separator=True,
    )
    window.add_action(
        "Camada", "layer.transform_numeric", "Transformar por valores…",
        lambda: transform_dialog(window), enabled=can_transform,
    )
    for key, label, mode in (("skew", "Inclinar", SKEW), ("distort", "Distorcer", DISTORT),
                             ("perspective", "Perspectiva", PERSPECTIVE)):
        window.add_action("Editar/Transformar", "transform." + key, label,
                          lambda m=mode: window.canvas.transform.begin(m), enabled=can_transform)
    window.add_action("Seleção", "selection.transform", "Transformar seleção",
                      lambda: window.canvas.transform.begin(target="selection"),
                      enabled=can_transform_selection, separator=True)
    window.add_action(
        "Camada", "layer.merge_visible", "Mesclar visíveis",
        lambda: run("layer_merge_visible"), shortcut="Ctrl+Shift+E", enabled=_has_doc,
    )
    window.add_action(
        "Camada", "layer.rasterize", "Rasterizar camada",
        lambda: run("layer_rasterize"), enabled=_is_generated,
    )

    mask = "Camada/Máscara de camada"  # caminho de menu: chave, não texto de tela
    for key, label, init in (
        ("reveal", "Revelar tudo", native.MASK_REVEAL_ALL),
        ("hide", "Ocultar tudo", native.MASK_HIDE_ALL),
        ("from_selection", "A partir da seleção", native.MASK_FROM_SELECTION),
    ):
        window.add_action(
            mask, "mask." + key, label,
            lambda init=init: run("layer_mask", native.MASK_ADD, init), enabled=_no_mask,
        )
    window.add_action(
        mask, "mask.invert", "Inverter", lambda: run("layer_mask", native.MASK_INVERT, 0),
        enabled=_has_mask, separator=True,
    )
    window.add_action(
        mask, "mask.fill_white", "Preencher com branco (mostrar)",
        lambda: run("layer_mask", native.MASK_FILL, 255), enabled=_has_mask,
    )
    window.add_action(
        mask, "mask.fill_black", "Preencher com preto (esconder)",
        lambda: run("layer_mask", native.MASK_FILL, 0), enabled=_has_mask,
    )
    window.add_action(
        mask, "mask.toggle", "Ativar/desativar",
        lambda: run("layer_mask", native.MASK_ENABLE, int(not _active(window.data)["mask_enabled"])),
        enabled=_has_mask,
    )
    window.add_action(
        mask, "mask.to_selection", "Carregar como seleção",
        lambda: run("layer_mask", native.MASK_TO_SELECTION, 0), enabled=_has_mask,
    )
    window.add_action(
        mask, "mask.apply", "Aplicar", lambda: run("layer_mask", native.MASK_APPLY, 0),
        enabled=_has_mask, separator=True,
    )
    window.add_action(
        mask, "mask.remove", "Excluir", lambda: run("layer_mask", native.MASK_REMOVE, 0),
        enabled=_has_mask,
    )

    modify = "Seleção/Modificar"
    selected = _has_selection(window)
    for key, label, operation, prompt, default, shortcut in (
        ("feather", "Difusão…", native.SELECTION_FEATHER, tr("Raio da difusão (px):"), 5.0, "Shift+F6"),
        ("expand", "Expandir…", native.SELECTION_EXPAND, tr("Expandir em (px):"), 5.0, None),
        ("contract", "Contrair…", native.SELECTION_CONTRACT, tr("Contrair em (px):"), 5.0, None),
        ("border", "Borda…", native.SELECTION_BORDER, tr("Largura da borda (px):"), 4.0, None),
        ("smooth", "Suavizar…", native.SELECTION_SMOOTH, tr("Raio da amostra (px):"), 2.0, None),
    ):
        window.add_action(
            modify, "selection." + key, label,
            lambda o=operation, t=label.rstrip("…"), p=prompt, v=default: _modify_selection(window, o, t, p, v),
            shortcut=shortcut, enabled=selected,
        )
