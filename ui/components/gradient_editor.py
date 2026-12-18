"""Editor de degradê com várias paradas (especificacao/19). Só edita a lista; o motor desenha.

Uma parada é [posição, r, g, b, a], tudo em 0..1, com a cor não pré-multiplicada,
como em `PxGradientStop`. A lista fica sempre em ordem de posição.
"""

from PySide6.QtCore import QPointF, QRectF, QSize, Qt, Signal
from PySide6.QtGui import QBrush, QColor, QLinearGradient, QPainter, QPen, QPixmap, QPolygonF
from PySide6.QtWidgets import (
    QColorDialog, QHBoxLayout, QLabel, QPushButton, QSpinBox, QToolButton, QVBoxLayout, QWidget,
)

from ui.translations import tr
from ui.style import checker_tile
from ui.themes import SPACE, tokens

MAX_STOPS = 16  # PX_GRADIENT_MAX_STOPS

# Predefinições: (nome, paradas). None = cores da frente e do fundo no momento do uso.
PRESETS = (
    ("Frente → fundo", None),
    ("Preto → branco", [[0, 0, 0, 0, 1], [1, 1, 1, 1, 1]]),
    ("Cor → transparente", "fg-clear"),
    ("Arco-íris", [[0, 1, 0, 0, 1], [0.2, 1, 0.85, 0, 1], [0.4, 0, 0.8, 0.2, 1], [0.6, 0, 0.75, 1, 1],
                   [0.8, 0.2, 0.2, 1, 1], [1, 0.8, 0, 1, 1]]),
    ("Pôr do sol", [[0, 0.16, 0.05, 0.35, 1], [0.45, 0.85, 0.2, 0.3, 1], [0.75, 1, 0.55, 0.15, 1],
                    [1, 1, 0.9, 0.55, 1]]),
    ("Cobre", [[0, 0.35, 0.13, 0.05, 1], [0.4, 0.85, 0.5, 0.3, 1], [0.6, 1, 0.82, 0.65, 1],
               [1, 0.45, 0.2, 0.08, 1]]),
)


def unit(rgb, alpha=1.0):
    """[r, g, b] de 0..255 como [r, g, b, a] de 0..1."""
    return [max(0, min(255, int(value))) / 255 for value in rgb[:3]] + [float(alpha)]


def two_colors(color, color2):
    return [[0.0, *color[:4]], [1.0, *color2[:4]]]


def preset_stops(stops, fg, bg):
    """Paradas concretas de uma predefinição (fg/bg em 0..255)."""
    if stops is None:
        return two_colors(unit(fg), unit(bg))
    if stops == "fg-clear":
        return two_colors(unit(fg), unit(fg, 0.0))
    return [list(map(float, stop)) for stop in stops]


def normalized(stops):
    """Cópia ordenada, com posição e cor limitadas a 0..1."""
    clean = [[max(0.0, min(1.0, float(value))) for value in stop[:5]] for stop in stops]
    return sorted(clean, key=lambda stop: stop[0])


def sample(stops, t):
    """Cor na posição t, em linha reta entre as paradas vizinhas (como px_gradient_sample)."""
    if not stops:
        return [0.0, 0.0, 0.0, 0.0]
    t = max(0.0, min(1.0, t))
    if t <= stops[0][0]:
        return list(stops[0][1:])
    for left, right in zip(stops, stops[1:]):
        if t <= right[0]:
            span = right[0] - left[0]
            k = (t - left[0]) / span if span > 1e-6 else 1.0
            return [a + (b - a) * k for a, b in zip(left[1:], right[1:])]
    return list(stops[-1][1:])


def qcolor(stop):
    r, g, b, a = (max(0.0, min(1.0, value)) for value in stop[1:5])
    return QColor.fromRgbF(r, g, b, a)


def paint_gradient(painter, rect, stops, light):
    """Xadrez de transparência + o degradê em `rect` (QRectF)."""
    t = tokens(light)
    tile = checker_tile(light, SPACE.x2 - 2)
    painter.save()
    painter.setPen(Qt.PenStyle.NoPen)
    painter.setBrush(QBrush(tile))
    painter.drawRect(rect)
    gradient = QLinearGradient(rect.left(), 0, rect.right(), 0)
    for stop in stops:
        gradient.setColorAt(stop[0], qcolor(stop))
    painter.setBrush(gradient)
    painter.drawRect(rect)
    painter.setPen(QPen(QColor(t.control_border), 1))
    painter.setBrush(Qt.BrushStyle.NoBrush)
    painter.drawRect(rect.adjusted(0.5, 0.5, -0.5, -0.5))
    painter.restore()


def gradient_icon(stops, light, width=64, height=16):
    pixmap = QPixmap(width, height)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    paint_gradient(painter, QRectF(0, 0, width, height), stops, light)
    painter.end()
    return pixmap


class GradientBar(QWidget):
    """Faixa do degradê com as paradas embaixo.

    Clique na faixa cria uma parada com a cor daquele ponto; arrastar uma parada
    a move; arrastar para baixo, longe da faixa, ou Delete a remove (mínimo de
    duas); clique duplo escolhe a cor.
    """

    changed = Signal()
    selectionChanged = Signal()
    colorRequested = Signal()
    PAD = 9
    BAR = 26
    MARK = 10

    def __init__(self, stops, light, parent=None):
        super().__init__(parent)
        self.light = light
        self.stops = normalized(stops)
        self.selected = 0
        self._dragging = False
        self._removing = False
        self.setMinimumSize(300, self.BAR + self.MARK + 14)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.setAccessibleName(tr("Paradas do degradê"))
        self.setToolTip(tr("Clique na faixa para criar uma parada · arraste para mover · "
                        "arraste para baixo ou Delete remove · clique duplo escolhe a cor"))

    def sizeHint(self):
        return QSize(360, self.BAR + self.MARK + 16)

    # ---- geometria ----

    def _bar(self):
        return QRectF(self.PAD, 2, self.width() - 2 * self.PAD, self.BAR)

    def _x(self, position):
        bar = self._bar()
        return bar.left() + position * bar.width()

    def _position(self, x):
        bar = self._bar()
        return max(0.0, min(1.0, (x - bar.left()) / max(1.0, bar.width())))

    def _marker_at(self, point):
        top = self._bar().bottom()
        if point.y() < top - 2:
            return None
        best, distance = None, self.MARK
        for index, stop in enumerate(self.stops):
            d = abs(point.x() - self._x(stop[0]))
            if d <= distance:
                best, distance = index, d
        return best

    # ---- edição ----

    def set_stops(self, stops, selected=0):
        self.stops = normalized(stops)
        self.selected = max(0, min(selected, len(self.stops) - 1))
        self.update()
        self.changed.emit()
        self.selectionChanged.emit()

    def set_selected(self, index):
        self.selected = max(0, min(index, len(self.stops) - 1))
        self.update()
        self.selectionChanged.emit()

    def current(self):
        return self.stops[self.selected]

    def update_current(self, *, position=None, color=None, alpha=None):
        stop = self.stops[self.selected]
        if color is not None:
            stop[1:4] = [max(0.0, min(1.0, value)) for value in color[:3]]
        if alpha is not None:
            stop[4] = max(0.0, min(1.0, alpha))
        if position is not None:
            stop[0] = max(0.0, min(1.0, position))
            self.stops.sort(key=lambda item: item[0])
            self.selected = next(i for i, item in enumerate(self.stops) if item is stop)
        self.update()
        self.changed.emit()

    def add_stop(self, position):
        if len(self.stops) >= MAX_STOPS:
            return False
        stop = [position, *sample(self.stops, position)]
        self.stops.append(stop)
        self.stops.sort(key=lambda item: item[0])
        self.selected = next(i for i, item in enumerate(self.stops) if item is stop)
        self.update()
        self.changed.emit()
        self.selectionChanged.emit()
        return True

    def remove_current(self):
        if len(self.stops) <= 2:
            return False
        del self.stops[self.selected]
        self.selected = min(self.selected, len(self.stops) - 1)
        self.update()
        self.changed.emit()
        self.selectionChanged.emit()
        return True

    # ---- eventos ----

    def mousePressEvent(self, event):
        if event.button() != Qt.MouseButton.LeftButton:
            return
        point = event.position()
        index = self._marker_at(point)
        if index is None and self._bar().adjusted(0, 0, 0, 4).contains(point):
            self.add_stop(self._position(point.x()))
            index = self.selected
        if index is None:
            return
        self.set_selected(index)
        self._dragging = True
        self._removing = False

    def mouseMoveEvent(self, event):
        if not self._dragging:
            return
        point = event.position()
        far = point.y() > self.height() + 24 and len(self.stops) > 2
        if far != self._removing:
            self._removing = far
            self.setCursor(Qt.CursorShape.ForbiddenCursor if far else Qt.CursorShape.ArrowCursor)
        self.update_current(position=self._position(point.x()))

    def mouseReleaseEvent(self, event):
        if self._dragging and self._removing:
            self.remove_current()
        self._dragging = self._removing = False
        self.unsetCursor()

    def mouseDoubleClickEvent(self, event):
        if self._marker_at(event.position()) is not None:
            self.colorRequested.emit()

    def keyPressEvent(self, event):
        key = event.key()
        if key in (Qt.Key.Key_Delete, Qt.Key.Key_Backspace):
            self.remove_current()
        elif key in (Qt.Key.Key_Left, Qt.Key.Key_Right):
            step = 0.01 if event.modifiers() & Qt.KeyboardModifier.ShiftModifier else 0.05
            sign = -1 if key == Qt.Key.Key_Left else 1
            self.update_current(position=self.current()[0] + sign * step)
        else:
            super().keyPressEvent(event)

    def paintEvent(self, event):
        t = tokens(self.light)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        bar = self._bar()
        paint_gradient(painter, bar, self.stops, self.light)
        top = bar.bottom() + 3
        for index, stop in enumerate(self.stops):
            x = self._x(stop[0])
            chosen = index == self.selected
            outline = QColor(t.accent if chosen and self.hasFocus() else t.strong if chosen else t.muted)
            arrow = QPolygonF([QPointF(x, top), QPointF(x - 6, top + 7), QPointF(x + 6, top + 7)])
            painter.setPen(QPen(outline, 1.5 if chosen else 1))
            painter.setBrush(QColor(t.strong if chosen else t.surface))
            painter.drawPolygon(arrow)
            swatch = QRectF(x - 6, top + 7, 12, 10)
            painter.setBrush(qcolor(stop) if stop[4] > 0.02 else QColor(t.field))
            painter.drawRect(swatch)


class GradientEditor(QWidget):
    """Faixa + campos da parada escolhida + predefinições; `stops()` devolve a lista atual."""

    changed = Signal()

    def __init__(self, stops, light, fg=(0, 0, 0), bg=(255, 255, 255), parent=None):
        super().__init__(parent)
        self.light = light
        self.fg, self.bg = tuple(fg), tuple(bg)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(8)

        presets = QHBoxLayout()
        presets.setSpacing(4)
        caption = QLabel(tr("Predefinições"))
        caption.setObjectName("muted")
        presets.addWidget(caption)
        self.preset_buttons = []
        for name, value in PRESETS:
            name = tr(name)
            button = QToolButton()
            button.setIcon(gradient_icon(preset_stops(value, self.fg, self.bg), light, 40, 16))
            button.setIconSize(QSize(40, 16))
            button.setToolTip(name)
            button.setAccessibleName(name)
            button.clicked.connect(lambda checked=False, v=value: self.bar.set_stops(preset_stops(v, self.fg,
                                                                                                   self.bg)))
            presets.addWidget(button)
            self.preset_buttons.append(button)
        presets.addStretch(1)
        layout.addLayout(presets)

        self.bar = GradientBar(stops or two_colors(unit(fg), unit(bg)), light, self)
        layout.addWidget(self.bar)

        row = QHBoxLayout()
        row.setSpacing(6)
        self.color = QPushButton()
        self.color.setAccessibleName(tr("Cor da parada"))
        self.color.clicked.connect(self.choose_color)
        self.alpha = QSpinBox()
        self.alpha.setRange(0, 100)
        self.alpha.setSuffix(" %")
        self.alpha.setAccessibleName(tr("Opacidade da parada"))
        self.position = QSpinBox()
        self.position.setRange(0, 100)
        self.position.setSuffix(" %")
        self.position.setAccessibleName(tr("Posição da parada"))
        self.remove = QPushButton(tr("Remover"))
        self.remove.clicked.connect(self.bar.remove_current)
        for label, widget in ((tr("Cor"), self.color), (tr("Opacidade"), self.alpha), (tr("Posição"), self.position)):
            text = QLabel(label)
            text.setBuddy(widget)
            row.addWidget(text)
            row.addWidget(widget)
        row.addStretch(1)
        row.addWidget(self.remove)
        layout.addLayout(row)

        self.alpha.valueChanged.connect(lambda value: self.bar.update_current(alpha=value / 100))
        self.position.valueChanged.connect(lambda value: self.bar.update_current(position=value / 100))
        self.bar.selectionChanged.connect(self._sync)
        self.bar.changed.connect(self._sync)
        self.bar.changed.connect(self.changed)
        self.bar.colorRequested.connect(self.choose_color)
        self._sync()

    def stops(self):
        return [list(stop) for stop in self.bar.stops]

    def set_stops(self, stops):
        self.bar.set_stops(stops)

    def choose_color(self):
        stop = self.bar.current()
        color = QColorDialog.getColor(qcolor([0, *stop[1:4], 1]), self, tr("Cor da parada"))
        if color.isValid():
            self.bar.update_current(color=(color.redF(), color.greenF(), color.blueF()))

    def _sync(self):
        stop = self.bar.current()
        for widget, value in ((self.alpha, stop[4]), (self.position, stop[0])):
            widget.blockSignals(True)
            widget.setValue(round(value * 100))
            widget.blockSignals(False)
        swatch = QPixmap(16, 16)
        swatch.fill(qcolor([0, *stop[1:4], 1]))
        self.color.setIcon(swatch)
        self.color.setText(qcolor([0, *stop[1:4], 1]).name().upper())
        self.remove.setEnabled(len(self.bar.stops) > 2)
