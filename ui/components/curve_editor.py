"""Editor visual de curvas; aplicação no motor."""

from PySide6.QtCore import QPointF, QRectF, Qt, Signal
from PySide6.QtGui import QColor, QLinearGradient, QPainter, QPainterPath, QPen, QPolygonF
from PySide6.QtWidgets import QWidget

from ui.translations import tr
from ui.themes import tokens

IDENTITY = [(0.0, 0.0), (1.0, 1.0)]
# Predefinições do diálogo Curvas (aplicadas ao canal mostrado), em 0..1.
CURVE_PRESETS = (
    (tr("Padrão"), IDENTITY),
    (tr("Contraste médio"), [(0.0, 0.0), (0.25, 0.2), (0.75, 0.8), (1.0, 1.0)]),
    (tr("Contraste forte"), [(0.0, 0.0), (0.25, 0.15), (0.75, 0.85), (1.0, 1.0)]),
    ("Clarear", [(0.0, 0.0), (0.5, 0.62), (1.0, 1.0)]),
    ("Escurecer", [(0.0, 0.0), (0.5, 0.38), (1.0, 1.0)]),
    ("Negativo", [(0.0, 1.0), (1.0, 0.0)]),
)
AUTO_CLIP = 0.001  # Automático: ignora 0,1% dos pixels em cada ponta do histograma


def auto_points(counts, clip=AUTO_CLIP):
    """Pontos preto e branco de um canal a partir do histograma; None se o canal não tiver faixa."""
    total = sum(counts)
    if not total:
        return None
    limit = total * clip
    low, seen = 0, 0
    while low < 255 and seen + counts[low] <= limit:
        seen += counts[low]
        low += 1
    high, seen = 255, 0
    while high > 0 and seen + counts[high] <= limit:
        seen += counts[high]
        high -= 1
    if high - low < 2 or (low == 0 and high == 255):
        return None
    return [(low / 255, 0.0), (high / 255, 1.0)]


class CurveEditor(QWidget):
    """Curva tonal por pontos: clique cria um ponto, arraste move, botão direito remove.

    O traçado exibido vem do próprio motor (`Engine.curve_lut`), então o que se
    vê é exatamente o que será aplicado. O ponto selecionado é o último tocado:
    os campos Entrada/Saída do diálogo leem e movem esse ponto.
    """

    changed = Signal()
    selectionChanged = Signal()
    CHANNELS = ("RGB", "Vermelho", "Verde", "Azul")
    SHORT = ("RGB", "R", "G", "B")
    COLORS = ("#d0d0d0", "#e5484d", "#30a46c", "#3e8bdd")  # cores dos canais, iguais nos dois temas
    MAX_POINTS = 16
    PAD = 10

    def __init__(self, engine, curves, light, parent=None):
        super().__init__(parent)
        self.engine = engine
        self.light = light
        self.points = [[tuple(p) for p in curve] or list(IDENTITY) for curve in curves]
        self.channel = 0
        self.dragging = None
        self.selected = None
        self.histogram, self.peak = engine.histogram(layer_only=True)
        self.setMinimumSize(280, 280)
        self.setMouseTracking(True)
        self.setCursor(Qt.CursorShape.CrossCursor)
        self.setAccessibleName(tr("Gráfico da curva de tons"))

    def set_channel(self, index):
        self.channel = index
        self.dragging = None
        self.selected = None
        self.update()
        self.selectionChanged.emit()

    def reset(self):
        self.points = [list(IDENTITY) for _ in self.points]
        for channel in range(len(self.points)):
            self.engine.set_curve(channel, self.points[channel])
        self.selected = None
        self.update()
        self.changed.emit()
        self.selectionChanged.emit()

    def set_points(self, channel, points):
        """Troca a curva inteira de um canal (predefinição, Automático)."""
        self.points[channel] = [tuple(p) for p in points]
        self.engine.set_curve(channel, self.points[channel])
        if channel == self.channel:
            self.selected = None
            self.selectionChanged.emit()
        self.update()
        self.changed.emit()

    def selected_point(self):
        """(entrada, saída) do ponto selecionado em 0..255, ou None."""
        if self.selected is None or self.selected >= len(self.points[self.channel]):
            return None
        x, y = self.points[self.channel][self.selected]
        return round(x * 255), round(y * 255)

    def move_selected(self, value_in, value_out):
        """Campos Entrada/Saída: move o ponto selecionado dentro dos vizinhos."""
        if self.selected_point() is None:
            return
        points = self.points[self.channel]
        index = self.selected
        low = points[index - 1][0] + 0.01 if index > 0 else 0.0
        high = points[index + 1][0] - 0.01 if index + 1 < len(points) else 1.0
        points[index] = (min(high, max(low, value_in / 255)), min(1.0, max(0.0, value_out / 255)))
        self._commit()

    # ---- geometria ----

    def _area(self):
        side = min(self.width(), self.height()) - 2 * self.PAD
        return QRectF((self.width() - side) / 2, (self.height() - side) / 2, side, side)

    def _to_widget(self, point):
        area = self._area()
        return QPointF(area.left() + point[0] * area.width(), area.bottom() - point[1] * area.height())

    def _to_curve(self, position):
        area = self._area()
        x = (position.x() - area.left()) / area.width()
        y = (area.bottom() - position.y()) / area.height()
        return min(1.0, max(0.0, x)), min(1.0, max(0.0, y))

    def _nearest(self, position):
        best, best_distance = None, 10.0
        for index, point in enumerate(self.points[self.channel]):
            delta = self._to_widget(point) - position
            distance = (delta.x() ** 2 + delta.y() ** 2) ** 0.5
            if distance < best_distance:
                best, best_distance = index, distance
        return best

    # ---- interação ----

    def _commit(self):
        self.engine.set_curve(self.channel, self.points[self.channel])
        self.update()
        self.changed.emit()
        self.selectionChanged.emit()

    def mousePressEvent(self, event):
        points = self.points[self.channel]
        index = self._nearest(event.position())
        if event.button() == Qt.MouseButton.RightButton:
            if index is not None and len(points) > 2:
                del points[index]
                self.selected = None
                self._commit()
            return
        if index is None and len(points) < self.MAX_POINTS:
            x, y = self._to_curve(event.position())
            index = sum(1 for p in points if p[0] < x)
            # um ponto novo precisa de espaço entre os vizinhos no eixo x
            left = points[index - 1][0] if index > 0 else -1.0
            right = points[index][0] if index < len(points) else 2.0
            if x - left < 0.01 or right - x < 0.01:
                return
            points.insert(index, (x, y))
        self.dragging = index
        self.selected = index
        self._drag_to(event.position())

    def mouseMoveEvent(self, event):
        if self.dragging is not None:
            self._drag_to(event.position())

    def mouseReleaseEvent(self, event):
        self.dragging = None

    def _drag_to(self, position):
        if self.dragging is None:
            return
        points = self.points[self.channel]
        index = self.dragging
        x, y = self._to_curve(position)
        low = points[index - 1][0] + 0.01 if index > 0 else 0.0
        high = points[index + 1][0] - 0.01 if index + 1 < len(points) else 1.0
        points[index] = (min(high, max(low, x)), y)
        self._commit()

    # ---- desenho ----

    def curve_color(self):
        return QColor(tokens(self.light).strong if self.channel == 0 else self.COLORS[self.channel])

    def paintEvent(self, event):
        t = tokens(self.light)
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        area = self._area()
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(QColor(t.field))
        p.drawRoundedRect(area, 4, 4)
        if self.histogram and self.peak:
            counts = self.histogram[self.channel]
            shape = QPolygonF([area.bottomLeft()])
            for value, count in enumerate(counts):
                height = min(1.0, count / self.peak) ** 0.5  # raiz: realça as contagens baixas
                shape.append(QPointF(area.left() + value / 255 * area.width(), area.bottom() - height * area.height()))
            shape.append(area.bottomRight())
            fill = QColor(t.text if self.channel == 0 else self.COLORS[self.channel])
            fill.setAlpha(34 if self.light else 38)
            p.setBrush(fill)
            p.drawPolygon(shape)
        p.setPen(QPen(QColor(t.border), 1))
        for i in range(1, 4):
            x = area.left() + area.width() * i / 4
            y = area.top() + area.height() * i / 4
            p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()))
            p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y))
        diagonal = QColor(t.muted)
        diagonal.setAlpha(130)
        p.setPen(QPen(diagonal, 1, Qt.PenStyle.DashLine))
        p.drawLine(area.bottomLeft(), area.topRight())

        lut = self.engine.curve_lut(self.channel)
        path = QPainterPath()
        for value, out in enumerate(lut):
            point = QPointF(area.left() + value / 255 * area.width(), area.bottom() - out / 255 * area.height())
            path.lineTo(point) if value else path.moveTo(point)
        color = self.curve_color()
        p.setBrush(Qt.BrushStyle.NoBrush)
        p.setPen(QPen(color, 2))
        p.drawPath(path)
        p.setPen(QPen(color, 1.5))
        for index, point in enumerate(self.points[self.channel]):
            p.setBrush(color if index == self.selected else QColor(t.field))
            p.drawEllipse(self._to_widget(point), 4.5, 4.5)


class TonalBar(QWidget):
    """Escala de tons sob o gráfico: preto → branco (a cor do canal, nos canais R, G e B)."""

    def __init__(self, editor, parent=None):
        super().__init__(parent)
        self.editor = editor
        self.setFixedHeight(6)
        self.setAccessibleName(tr("Escala de tons de 0 a 255"))
        editor.selectionChanged.connect(self.update)

    def paintEvent(self, event):
        area = self.editor._area()
        x = self.editor.mapTo(self.parentWidget(), area.topLeft().toPoint()).x() - self.x()
        rect = QRectF(x, 0, area.width(), self.height())
        gradient = QLinearGradient(rect.topLeft(), rect.topRight())
        gradient.setColorAt(0, QColor(Qt.GlobalColor.black))
        end = QColor(Qt.GlobalColor.white) if self.editor.channel == 0 else QColor(CurveEditor.COLORS[self.editor.channel])
        gradient.setColorAt(1, end)
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(gradient)
        p.drawRoundedRect(rect, 3, 3)
