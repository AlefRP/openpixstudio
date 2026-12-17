"""Painel Navegador e Info (especificacao/21).

Miniatura do documento com o retângulo da área visível, zoom em escala logarítmica e,
embaixo, as leituras do Info: posição e cor sob o cursor, tamanho do documento, da
seleção e da camada ativa. Só apresenta e avisa a intenção; quem chama o motor é o
fluxo em ui/features/doc_panels.py.
"""

import math

from PySide6.QtCore import QPointF, QRectF, QSize, Qt, Signal
from PySide6.QtGui import QColor, QImage, QPainter, QPen
from PySide6.QtWidgets import QFrame, QGridLayout, QHBoxLayout, QLabel, QSlider, QVBoxLayout, QWidget

from ui.translations import tr
from ui.components.common import tool_button
from ui.style import checker_brush
from ui.themes import SPACE, tokens

ZOOM_MIN, ZOOM_MAX = 0.01, 32.0  # VIEW_ZOOM_MIN/MAX em src/editor/view.h
ZOOM_STEPS = 100  # posições do controle por oitava (dobro do zoom)


def zoom_to_slider(zoom):
    return round(math.log2(min(max(zoom, ZOOM_MIN), ZOOM_MAX)) * ZOOM_STEPS)


def slider_to_zoom(value):
    return min(max(2.0 ** (value / ZOOM_STEPS), ZOOM_MIN), ZOOM_MAX)


class NavigatorView(QWidget):
    """Miniatura com o retângulo da área visível; clicar ou arrastar centraliza a vista."""

    centerRequested = Signal(float, float)  # ponto da imagem (px do documento)

    def __init__(self):
        super().__init__()
        self.setMinimumSize(QSize(160, 110))
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.light = False
        self.image = QImage()
        self.doc_size = (0, 0)
        self.visible = None  # QRectF em px do documento
        self._scaled = None
        self._scaled_key = None

    def set_view(self, image, doc_size, visible):
        self.image = image if image is not None else QImage()
        self.doc_size = doc_size
        self.visible = visible
        self.update()

    def _target(self):
        """Retângulo onde a miniatura é desenhada (proporção do documento, centrado)."""
        w, h = self.doc_size
        if w <= 0 or h <= 0:
            return QRectF()
        area = QRectF(self.rect()).adjusted(6, 6, -6, -6)
        scale = min(area.width() / w, area.height() / h)
        tw, th = w * scale, h * scale
        return QRectF(area.center().x() - tw / 2, area.center().y() - th / 2, tw, th)

    def paintEvent(self, event):
        painter = QPainter(self)
        t = tokens(self.light)
        painter.fillRect(self.rect(), QColor(t.canvas))
        target = self._target()
        if target.isEmpty() or self.image.isNull():
            return
        key = (self.image.cacheKey(), int(target.width()), int(target.height()))
        if key != self._scaled_key:  # reamostra só quando a imagem ou o tamanho mudam
            self._scaled = self.image.scaled(
                max(1, int(target.width())), max(1, int(target.height())),
                Qt.AspectRatioMode.IgnoreAspectRatio, Qt.TransformationMode.SmoothTransformation,
            )
            self._scaled_key = key
        painter.save()
        painter.setClipRect(target)
        painter.fillRect(target, checker_brush(self.light, SPACE.x2 - 2))
        painter.restore()
        painter.drawImage(target.topLeft(), self._scaled)
        painter.setPen(QPen(QColor(t.border), 1))
        painter.drawRect(target.adjusted(-0.5, -0.5, 0.5, 0.5))
        if self.visible is not None:
            w, h = self.doc_size
            sx, sy = target.width() / w, target.height() / h
            box = QRectF(target.left() + self.visible.left() * sx, target.top() + self.visible.top() * sy,
                         self.visible.width() * sx, self.visible.height() * sy).intersected(target)
            if not box.isEmpty():
                painter.setPen(QPen(QColor(t.accent), 2))
                painter.drawRect(box.adjusted(1, 1, -1, -1))

    def _emit_center(self, position):
        target = self._target()
        if target.isEmpty():
            return
        w, h = self.doc_size
        x = (position.x() - target.left()) / target.width() * w
        y = (position.y() - target.top()) / target.height() * h
        self.centerRequested.emit(min(max(x, 0.0), float(w)), min(max(y, 0.0), float(h)))

    def mousePressEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton:
            self._emit_center(event.position())

    def mouseMoveEvent(self, event):
        if event.buttons() & Qt.MouseButton.LeftButton:
            self._emit_center(event.position())


class NavigatorPanel(QWidget):
    """Navegador com as leituras do Info logo abaixo (uma aba só no painel lateral)."""

    viewRequested = Signal(float, float, float)  # zoom (<= 0 mantém), centro x, centro y

    def __init__(self, *, light=False):
        super().__init__()
        self.light = light
        self._center = (0.0, 0.0)
        self._syncing = False
        layout = QVBoxLayout(self)
        layout.setContentsMargins(7, 8, 7, 6)
        layout.setSpacing(6)
        self.view = NavigatorView()
        self.view.light = light
        self.view.centerRequested.connect(lambda x, y: self.viewRequested.emit(0.0, x, y))
        layout.addWidget(self.view, 1)
        row = QHBoxLayout()
        row.setSpacing(4)
        self.zoom_out = tool_button("minus", tr("Diminuir zoom"), lambda: self._step(-1), light=light)
        self.zoom_in = tool_button("plus", tr("Aumentar zoom"), lambda: self._step(1), light=light)
        self.slider = QSlider(Qt.Orientation.Horizontal)
        self.slider.setRange(zoom_to_slider(ZOOM_MIN), zoom_to_slider(ZOOM_MAX))
        self.slider.setToolTip(tr("Zoom"))
        self.slider.valueChanged.connect(self._slider_moved)
        self.zoom_label = QLabel("—")
        self.zoom_label.setMinimumWidth(46)
        self.zoom_label.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        row.addWidget(self.zoom_out)
        row.addWidget(self.slider, 1)
        row.addWidget(self.zoom_in)
        row.addWidget(self.zoom_label)
        layout.addLayout(row)
        line = QFrame()
        line.setObjectName("hairline")
        line.setFixedHeight(1)
        layout.addWidget(line)
        grid = QGridLayout()
        grid.setHorizontalSpacing(8)
        grid.setVerticalSpacing(3)
        self.values = {}
        for row_index, (key, title) in enumerate((
            ("position", tr("Posição")), ("color", tr("Cor")), ("document", "Documento"),
            ("selection", tr("Seleção")), ("layer", tr("Camada")),
        )):
            caption = QLabel(title)
            caption.setObjectName("muted")
            value = QLabel("—")
            value.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
            grid.addWidget(caption, row_index, 0)
            grid.addWidget(value, row_index, 1)
            self.values[key] = value
        self.swatch = QLabel()
        self.swatch.setFixedSize(14, 14)
        grid.addWidget(self.swatch, 1, 2)
        grid.setColumnStretch(1, 1)
        layout.addLayout(grid)
        self.show_pointer(None, None)

    def set_light(self, light):
        self.light = light
        self.view.light = light
        self.view.update()

    def _step(self, direction):
        self.viewRequested.emit(slider_to_zoom(self.slider.value() + direction * ZOOM_STEPS // 2), *self._center)

    def _slider_moved(self, value):
        if not self._syncing:
            self.viewRequested.emit(slider_to_zoom(value), *self._center)

    def sync(self, state, image, viewport):
        """state: retrato do motor; image: composição (QImage); viewport: (largura, altura) da área."""
        document = state.get("doc")
        for widget in (self.slider, self.zoom_in, self.zoom_out):
            widget.setEnabled(bool(document))
        if not document:
            self.view.set_view(None, (0, 0), None)
            self.zoom_label.setText("—")
            for key in ("document", "selection", "layer"):
                self.values[key].setText("—")
            self.show_pointer(None, None)
            return
        zoom = document["zoom"]
        width, height = viewport
        visible = QRectF(-document["x"] / zoom, -document["y"] / zoom, width / zoom, height / zoom)
        self._center = (visible.center().x(), visible.center().y())
        self.view.set_view(image, (document["w"], document["h"]), visible)
        self._syncing = True
        try:
            self.slider.setValue(zoom_to_slider(zoom))
        finally:
            self._syncing = False
        self.zoom_label.setText(f"{zoom * 100:.0f}%")
        self.values["document"].setText(f'{document["w"]} × {document["h"]} px · {document["ppi"]:g} ppi')
        bounds = document.get("selection_bounds")
        self.values["selection"].setText(
            f"{bounds[2]} × {bounds[3]} px em ({bounds[0]}, {bounds[1]})" if bounds else "—")
        layer = document["layers"][document["active"]]
        picked = sum(1 for item in document["layers"] if item.get("picked"))
        extra = f" · {picked} escolhidas" if picked > 1 else ""
        self.values["layer"].setText(f'{layer["w"]} × {layer["h"]} px em ({layer["x"]}, {layer["y"]}){extra}')

    def show_pointer(self, point, color):
        """point: QPointF em px do documento (ou None fora da imagem); color: QColor do pixel composto."""
        if point is None:
            self.values["position"].setText("—")
            self.values["color"].setText("—")
            self.swatch.setStyleSheet("")
            return
        self.values["position"].setText(f"X {math.floor(point.x())}   Y {math.floor(point.y())}")
        if color is None:
            self.values["color"].setText("—")
            self.swatch.setStyleSheet("")
            return
        self.values["color"].setText(
            f"R {color.red()}  G {color.green()}  B {color.blue()}  A {color.alpha()}")
        self.swatch.setStyleSheet(
            f"background: rgba({color.red()},{color.green()},{color.blue()},{color.alpha()});"
            f"border: 1px solid {tokens(self.light).control_border};")


def image_point(state, x, y):
    """Ponto da tela da área de desenho (já sem a régua) para px do documento, ou None."""
    document = state.get("doc")
    if not document or document["zoom"] <= 0:
        return None
    return QPointF((x - document["x"]) / document["zoom"], (y - document["y"]) / document["zoom"])
