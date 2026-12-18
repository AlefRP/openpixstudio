"""Histogram presentation; counts are supplied by the native engine."""

from PySide6.QtCore import Qt, QPointF, Signal
from PySide6.QtGui import QColor, QPainter, QPainterPath
from PySide6.QtWidgets import QComboBox, QFormLayout, QVBoxLayout, QWidget
from ui.translations import tr
from ui.themes import tokens


class HistogramPlot(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.counts = None
        self.light = False
        self.setMinimumHeight(40)
        self.setAccessibleName(tr("Distribuição de tons de 0 a 255"))

    def paintEvent(self, event):
        painter = QPainter(self)
        t = tokens(self.light)
        area = self.rect().adjusted(5, 5, -5, -19)
        painter.fillRect(area, QColor(t.field))
        painter.setPen(QColor(t.control_border))
        painter.drawRect(area)
        peak = max(self.counts) if self.counts else 0
        if peak:
            path = QPainterPath(QPointF(area.left(), area.bottom()))
            for index, count in enumerate(self.counts):
                path.lineTo(area.left() + index * area.width() / 255,
                            area.bottom() - count * area.height() / peak)
            path.lineTo(area.right(), area.bottom())
            path.closeSubpath()
            painter.fillPath(path, QColor(t.muted))
        else:
            painter.setPen(QColor(t.muted))
            painter.drawText(area, Qt.AlignmentFlag.AlignCenter, tr("Sem pixels visíveis"))
        painter.setPen(QColor(t.muted))
        painter.drawText(5, self.height() - 3, "0")
        painter.drawText(self.width() - 29, self.height() - 3, "255")


class HistogramPanel(QWidget):
    sourceChanged = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.bins = None
        self.setToolTip(tr("Acima de um milhão de pixels, o histograma usa amostragem regular."))
        layout = QVBoxLayout(self)
        layout.setContentsMargins(7, 5, 7, 5)
        layout.setSpacing(3)
        form = QFormLayout()
        form.setVerticalSpacing(3)
        self.source = QComboBox()
        self.source.addItems([tr("Imagem composta"), tr("Camada ativa")])
        self.channel = QComboBox()
        self.channel.addItems(["Luminosidade", "Vermelho", "Verde", "Azul"])
        form.addRow(tr("Origem"), self.source)
        form.addRow(tr("Canal"), self.channel)
        layout.addLayout(form)
        self.plot = HistogramPlot()
        layout.addWidget(self.plot, 1)
        self.source.currentIndexChanged.connect(lambda: self.sourceChanged.emit())
        self.channel.currentIndexChanged.connect(self._redraw)

    def set_data(self, bins, light):
        self.bins = bins
        self.plot.light = light
        self._redraw()

    def _redraw(self):
        self.plot.counts = self.bins[self.channel.currentIndex()] if self.bins else None
        self.plot.update()
