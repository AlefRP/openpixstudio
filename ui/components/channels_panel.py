"""Painel Canais (especificacao/21).

Lista a composição RGB, os canais Vermelho, Verde e Azul (miniaturas em tons de cinza
da composição) e os canais alfa salvos no documento. Duplo clique carrega o canal como
seleção; os botões salvam a seleção como canal novo e excluem um canal alfa. Só
apresenta e avisa a intenção; o fluxo em ui/features/doc_panels.py chama o motor.
"""

from PySide6.QtCore import QSize, Qt, Signal
from PySide6.QtGui import QIcon, QImage, QPainter, QPixmap
from PySide6.QtWidgets import QHBoxLayout, QListWidgetItem, QVBoxLayout, QWidget

from ui.translations import tr
from ui.components.common import tool_button
from ui.components.empty_list import EmptyStateList
from ui.style import checker_brush, icon
from ui.themes import SPACE

THUMB = 34
COMPOSITE = ("RGB", "Vermelho", "Verde", "Azul")  # linhas 0..3; canais alfa vêm depois


def channel_thumbnails(image, light=False, side=THUMB):
    """Miniaturas (RGB, R, G, B) de uma composição RGBA, sobre xadrez para o alfa."""
    blank = QPixmap(side, side)
    blank.fill(Qt.GlobalColor.transparent)
    if image is None or image.isNull():
        return [blank] * 4
    small = image.scaled(side, side, Qt.AspectRatioMode.KeepAspectRatio,
                         Qt.TransformationMode.SmoothTransformation).convertToFormat(QImage.Format.Format_RGBA8888)
    w, h, stride = small.width(), small.height(), small.bytesPerLine()
    data = bytes(small.constBits())[: stride * h]
    out = []
    composite = QPixmap(side, side)
    composite.fill(Qt.GlobalColor.transparent)
    painter = QPainter(composite)
    x0, y0 = (side - w) // 2, (side - h) // 2
    painter.fillRect(x0, y0, w, h, checker_brush(light, SPACE.x1))
    painter.drawImage(x0, y0, small)
    painter.end()
    out.append(composite)
    for channel in range(3):
        rows = b"".join(data[y * stride: y * stride + w * 4][channel::4] for y in range(h))
        gray = QImage(rows, w, h, w, QImage.Format.Format_Grayscale8).copy()
        pixmap = QPixmap(side, side)
        pixmap.fill(Qt.GlobalColor.transparent)
        painter = QPainter(pixmap)
        painter.drawImage(x0, y0, gray)
        painter.end()
        out.append(pixmap)
    return out


class ChannelsPanel(QWidget):
    loadRequested = Signal(int)  # linha: 0 RGB (luminosidade), 1..3 R/G/B, 4+ canal alfa
    saveRequested = Signal()
    deleteRequested = Signal(int)  # índice do canal alfa

    def __init__(self, *, light=False):
        super().__init__()
        self.light = light
        self._key = None
        layout = QVBoxLayout(self)
        layout.setContentsMargins(7, 8, 7, 5)
        layout.setSpacing(7)
        self.list = EmptyStateList(tr("Abra uma imagem para ver os canais."))
        self.list.setIconSize(QSize(THUMB, THUMB))
        self.list.setSpacing(0)
        self.list.itemDoubleClicked.connect(lambda item: self.loadRequested.emit(self.list.row(item)))
        self.list.currentRowChanged.connect(lambda row: self._sync_buttons())
        layout.addWidget(self.list, 1)
        row = QHBoxLayout()
        row.setSpacing(0)
        self.load_button = tool_button("square-dashed", tr("Carregar canal como seleção"),
                                       lambda: self.loadRequested.emit(self.list.currentRow()), light=light)
        self.save_button = tool_button("plus", tr("Salvar seleção como canal"), self.saveRequested.emit, light=light)
        self.delete_button = tool_button("trash", tr("Excluir canal alfa"),
                                         lambda: self.deleteRequested.emit(self.list.currentRow() - len(COMPOSITE)),
                                         light=light)
        for button in (self.load_button, self.save_button, self.delete_button):
            row.addWidget(button)
        row.addStretch(1)
        layout.addLayout(row)
        self._selection = False
        self._pending = None

    def showEvent(self, event):
        super().showEvent(event)
        if self._pending is not None:  # miniaturas só quando a aba aparece
            self.sync(*self._pending)

    def set_light(self, light):
        self.light = light
        self._key = None

    def _sync_buttons(self):
        row = self.list.currentRow()
        self.load_button.setEnabled(row >= 0)
        self.delete_button.setEnabled(row >= len(COMPOSITE))
        self.save_button.setEnabled(self._selection)

    def sync(self, state, image):
        document = state.get("doc")
        self._selection = bool(document and document.get("selection"))
        if not self.isVisible():
            self._pending = (state, image)
            return
        self._pending = None
        names = tuple(document.get("channels", [])) if document else ()
        key = (document["id"], document["version"], names, self.light) if document else None
        if key != self._key:
            self._key = key
            row = self.list.currentRow()
            self.list.clear()
            if document:
                thumbs = channel_thumbnails(image, self.light)
                hints = (tr("Duplo clique: seleção pela luminosidade"),) + (
                    tr("Duplo clique: seleção pela intensidade do canal"),) * 3
                for index, name in enumerate(COMPOSITE):
                    item = QListWidgetItem(QIcon(thumbs[index]), name)
                    item.setToolTip(hints[index])
                    item.setSizeHint(QSize(100, THUMB + 8))
                    self.list.addItem(item)
                alpha = icon("square-dashed", self.light)
                for name in names:
                    item = QListWidgetItem(alpha, name)
                    item.setToolTip(tr("Canal alfa · duplo clique: carregar como seleção"))
                    item.setSizeHint(QSize(100, THUMB + 8))
                    self.list.addItem(item)
                if 0 <= row < self.list.count():
                    self.list.setCurrentRow(row)
        self.list.sync_empty_state()
        self._sync_buttons()
