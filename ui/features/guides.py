"""Guias e encaixe (especificacao/17).

As guias moram no documento (histórico e arquivo); aqui ficam só os gestos e o
desenho: arrastar de uma régua cria uma guia, a ferramenta Mover arrasta uma guia
existente e soltá-la sobre a régua (ou fora da tela) a exclui. O encaixe é feito
pelo motor; a interface só diz o que está ligado.
"""

from PySide6.QtCore import QObject, QPointF, Qt
from PySide6.QtGui import QColor, QPen
from PySide6.QtWidgets import (
    QButtonGroup, QDialog, QDialogButtonBox, QDoubleSpinBox, QFormLayout, QRadioButton, QVBoxLayout,
)

from ui.translations import tr
from ui import native

RULER = 20  # largura das réguas do canvas, em px de tela
HIT = 4     # distância, em px de tela, para pegar uma guia
GUIDE_COLOR = QColor(0, 200, 230)


class GuideInteraction(QObject):
    def __init__(self, window):
        super().__init__(window)
        self.window = window
        self.canvas = window.canvas
        self.visible = True
        self.locked = False
        self.drag = None  # (índice ou -1 para guia nova, vertical, posição)
        self.hovering = False

    # ---- coordenadas ----

    def _doc(self):
        return self.canvas.state.get("doc")

    def _to_document(self, point):
        doc = self._doc()
        return ((point.x() - RULER - doc["x"]) / doc["zoom"], (point.y() - RULER - doc["y"]) / doc["zoom"])

    def _hit(self, point):
        doc = self._doc()
        if not doc or not self.visible:
            return None
        z = doc["zoom"]
        for index, (vertical, position) in enumerate(doc.get("guides", [])):
            screen = (doc["x"] if vertical else doc["y"]) + RULER + position * z
            if abs((point.x() if vertical else point.y()) - screen) <= HIT:
                return index
        return None

    # ---- desenho ----

    def paint(self, painter):
        doc = self._doc()
        if not doc or not self.visible:
            return
        guides = list(doc.get("guides", []))
        if self.drag is not None:
            index, vertical, position = self.drag
            if index < 0:
                guides.append([vertical, position])
            else:
                guides[index] = [vertical, position]
        pen = QPen(GUIDE_COLOR, 1)
        pen.setCosmetic(True)
        painter.save()
        painter.setClipRect(RULER, RULER, self.canvas.width() - RULER, self.canvas.height() - RULER)
        painter.setPen(pen)
        z = doc["zoom"]
        for vertical, position in guides:
            # no centro de um pixel de tela: linha de 1 px nítida, sem virar duas linhas claras
            if vertical:
                x = round(doc["x"] + RULER + position * z) + 0.5
                painter.drawLine(QPointF(x, RULER), QPointF(x, self.canvas.height()))
            else:
                y = round(doc["y"] + RULER + position * z) + 0.5
                painter.drawLine(QPointF(RULER, y), QPointF(self.canvas.width(), y))
        painter.restore()

    # ---- gestos ----

    def press(self, event):
        doc = self._doc()
        if not doc or event.button() != Qt.MouseButton.LeftButton:
            return False
        point = event.position()
        if self.visible and not self.locked:
            if point.y() < RULER <= point.x():  # régua de cima: guia horizontal
                self.drag = (-1, False, self._to_document(point)[1])
                return True
            if point.x() < RULER <= point.y():  # régua da esquerda: guia vertical
                self.drag = (-1, True, self._to_document(point)[0])
                return True
            if self.canvas.state.get("tool") == 0:  # ferramenta Mover pega guias existentes
                index = self._hit(point)
                if index is not None:
                    vertical, position = doc["guides"][index]
                    self.drag = (index, bool(vertical), position)
                    return True
        return False

    def move(self, event):
        point = event.position()
        if self.drag is None:
            near = (self.canvas.state.get("tool") == 0 and not self.locked and self._hit(point) is not None)
            if near:
                vertical = self._doc()["guides"][self._hit(point)][0]
                self.canvas.setCursor(Qt.CursorShape.SplitHCursor if vertical else Qt.CursorShape.SplitVCursor)
            elif self.hovering:
                self.canvas.unsetCursor()
            self.hovering = near
            return False
        index, vertical, _ = self.drag
        x, y = self._to_document(point)
        position = x if vertical else y
        if not event.modifiers() & Qt.KeyboardModifier.ShiftModifier:
            position = round(position)  # guias caem nas bordas dos pixels; Shift deixa fracionário
        self.drag = (index, vertical, position)
        self.canvas.update()
        return True

    def release(self, event):
        if self.drag is None:
            return False
        index, vertical, position = self.drag
        self.drag = None
        point = event.position()
        outside = (point.x() < RULER or point.y() < RULER or point.x() > self.canvas.width()
                   or point.y() > self.canvas.height())
        engine = self.window.engine
        if index < 0:
            if not outside:
                engine.call("guide", native.GUIDE_ADD, -1, int(vertical), float(position))
        elif outside:
            engine.call("guide", native.GUIDE_REMOVE, index, 0, 0.0)
        else:
            engine.call("guide", native.GUIDE_MOVE, index, 0, float(position))
        self.window.refresh()
        return True


def new_guide_dialog(window):
    """Orientação e posição de uma guia nova; None se cancelar."""
    dialog = QDialog(window)
    dialog.setWindowTitle(tr("Nova guia"))
    layout = QVBoxLayout(dialog)
    form = QFormLayout()
    horizontal, vertical = QRadioButton(tr("Horizontal")), QRadioButton(tr("Vertical"))
    vertical.setChecked(True)
    group = QButtonGroup(dialog)
    group.addButton(horizontal)
    group.addButton(vertical)
    form.addRow(tr("Orientação"), horizontal)
    form.addRow("", vertical)
    position = QDoubleSpinBox()
    position.setRange(-20000, 40000)
    position.setDecimals(1)
    position.setSuffix(" px")
    form.addRow(tr("Posição"), position)
    layout.addLayout(form)
    buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel)
    buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
    buttons.accepted.connect(dialog.accept)
    buttons.rejected.connect(dialog.reject)
    layout.addWidget(buttons)
    try:
        return (vertical.isChecked(), position.value()) if dialog.exec() else None
    finally:
        dialog.deleteLater()


def install(window):
    engine = window.engine
    guides = GuideInteraction(window)
    window.guides = guides
    window.canvas.interactions.append(guides)
    has_doc = lambda state: "doc" in state  # noqa: E731

    def toggle(attribute):
        def apply(checked):
            setattr(guides, attribute, checked)
            window.canvas.update()
        return apply

    show = window.add_action("Exibir/Guias", "guides.show", "Mostrar guias", lambda: None,
                             shortcut="Ctrl+;", separator=True)
    show.setCheckable(True)
    show.setChecked(True)
    show.toggled.connect(toggle("visible"))
    lock = window.add_action("Exibir/Guias", "guides.lock", "Bloquear guias", lambda: None, shortcut="Ctrl+Alt+;")
    lock.setCheckable(True)
    lock.toggled.connect(toggle("locked"))

    def add_guide():
        value = new_guide_dialog(window)
        if value is not None:
            engine.call("guide", native.GUIDE_ADD, -1, int(value[0]), float(value[1]))
            window.refresh()

    window.add_action("Exibir/Guias", "guides.new", "Nova guia…", add_guide, enabled=has_doc)
    window.add_action("Exibir/Guias", "guides.clear", "Limpar guias",
                      lambda: (engine.call("guide", native.GUIDE_CLEAR, -1, 0, 0.0), window.refresh()),
                      enabled=lambda state: bool(state.get("doc", {}).get("guides")))

    # Encaixe: o motor guarda; a grade só conta enquanto estiver à mostra.
    wanted = {"snap": True, "snap_guides": True, "snap_bounds": True, "snap_grid": True}

    def push(state=None):
        state = state or engine.state()
        current = state.get("view", {})
        desired = dict(wanted)
        desired["snap_grid"] = wanted["snap_grid"] and getattr(window.canvas, "show_grid", False)
        desired["grid_step"] = getattr(window.canvas, "grid_step", 32)
        changed = False
        for name, value in desired.items():
            if current.get(name) != int(value):
                engine.call("setting", name, float(value))
                changed = True
        return changed

    def set_wanted(name):
        def apply(checked):
            wanted[name] = checked
            push()
        return apply

    snap = window.add_action("Exibir", "snap.toggle", "Encaixar", lambda: None, shortcut="Ctrl+Shift+;")
    snap.setCheckable(True)
    snap.setChecked(True)
    snap.toggled.connect(set_wanted("snap"))
    for key, label in (("snap_guides", "Guias"), ("snap_grid", "Grade"), ("snap_bounds", "Limites do documento")):
        action = window.add_action("Exibir/Encaixar em", "snap." + key, label, lambda: None)
        action.setCheckable(True)
        action.setChecked(True)
        action.toggled.connect(set_wanted(key))
    window.stateRefreshed.connect(lambda state: push(state) and None)
    push()
