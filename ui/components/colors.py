from ui.translations import tr
from ui.themes import accent_base
from PySide6.QtCore import Qt, QPointF, Signal
from PySide6.QtGui import QColor, QPainter, QLinearGradient, QPen
from PySide6.QtWidgets import (
    QWidget,
    QVBoxLayout,
    QHBoxLayout,
    QToolButton,
    QLineEdit,
    QLabel,
    QSpinBox,
    QSlider,
)


class ColorSquare(QWidget):
    changed = Signal(QColor)

    def __init__(self):
        super().__init__()
        self.color = QColor("black")
        self.hue = 0
        self.setMinimumSize(120, 70)
        self.setMaximumHeight(280)

    def paintEvent(self, event):
        p = QPainter(self)
        r = self.rect().adjusted(1, 1, -1, -1)
        grad = QLinearGradient(0, 0, self.width(), 0)
        grad.setColorAt(0, Qt.GlobalColor.white)
        grad.setColorAt(1, QColor.fromHsv(self.hue, 255, 255))
        p.fillRect(r, grad)
        grad = QLinearGradient(0, 0, 0, self.height())
        grad.setColorAt(0, QColor(0, 0, 0, 0))
        grad.setColorAt(1, Qt.GlobalColor.black)
        p.fillRect(r, grad)
        x = self.color.hsvSaturationF() * r.width() + 1
        y = (1 - self.color.valueF()) * r.height() + 1
        x = max(4, min(r.width() - 3, x))
        y = max(4, min(r.height() - 3, y))
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(QPen(Qt.GlobalColor.black, 3))
        p.drawEllipse(QPointF(x, y), 4, 4)
        p.setPen(QPen(Qt.GlobalColor.white, 1.5))
        p.drawEllipse(QPointF(x, y), 4, 4)

    def choose(self, event):
        s = max(0, min(1, event.position().x() / max(1, self.width())))
        v = 1 - max(0, min(1, event.position().y() / max(1, self.height())))
        self.color = QColor.fromHsvF(self.hue / 359, s, v)
        self.update()
        self.changed.emit(self.color)

    def mousePressEvent(self, e):
        if e.button() == Qt.MouseButton.LeftButton:
            self.choose(e)

    def mouseMoveEvent(self, e):
        if e.buttons() & Qt.MouseButton.LeftButton:
            self.choose(e)


class ColorPanel(QWidget):
    changed = Signal(int, QColor)

    def __init__(self):
        super().__init__()
        self.target = 0
        self.colors = [QColor("black"), QColor("white")]
        layout = QVBoxLayout(self)
        layout.setContentsMargins(9, 9, 9, 9)
        layout.setSpacing(6)
        row = QHBoxLayout()
        self.swatches = []
        for i, name in enumerate([tr("Frente"), tr("Fundo")]):
            b = QToolButton()
            b.setFixedSize(26, 23)
            b.setCheckable(True)
            b.setToolTip(name)
            b.clicked.connect(lambda _, v=i: self.select(v))
            self.swatches.append(b)
            row.addWidget(b)
            row.addWidget(QLabel(name))
        row.addStretch()
        layout.addLayout(row)
        row = QHBoxLayout()
        self.square = ColorSquare()
        self.square.changed.connect(self.set_color)
        row.addWidget(self.square, 1)
        self.hue = QSlider(Qt.Orientation.Vertical)
        self.hue.setRange(0, 359)
        self.hue.setInvertedAppearance(True)
        self.hue.setFixedWidth(16)
        self.hue.setStyleSheet(
            "QSlider::groove:vertical {width:12px;background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 red,stop:0.17 yellow,stop:0.33 lime,stop:0.5 cyan,stop:0.67 blue,stop:0.83 magenta,stop:1 red);} QSlider::handle:vertical {height:3px;margin:0 -2px;background:white;border:1px solid #555;}"
        )
        self.hue.valueChanged.connect(self.set_hue)
        row.addWidget(self.hue)
        layout.addLayout(row, 1)
        row = QHBoxLayout()
        self.rgb = []
        for name in "RGB":
            spin = QSpinBox()
            spin.setRange(0, 255)
            spin.setPrefix(name + " ")
            spin.setMinimumWidth(45)
            spin.valueChanged.connect(self.from_rgb)
            self.rgb.append(spin)
            row.addWidget(spin)
        layout.addLayout(row)
        row = QHBoxLayout()
        row.addWidget(QLabel("#"))
        self.hex = QLineEdit()
        self.hex.setMaxLength(6)
        self.hex.setMaximumWidth(85)
        self.hex.editingFinished.connect(self.from_hex)
        row.addWidget(self.hex)
        row.addStretch()
        row.addWidget(QLabel(tr("RGB / 8 bits")))
        layout.addLayout(row)
        self.sync([[0, 0, 0], [255, 255, 255]])

    def select(self, i):
        self.target = i
        self.sync_controls()

    def sync(self, colors):
        self.colors = [QColor(*c) for c in colors]
        self.sync_controls()

    def sync_controls(self):
        c = self.colors[self.target]
        self.square.color = c
        if c.hsvHue() >= 0:
            self.square.hue = c.hsvHue()
        self.square.update()
        self.hue.blockSignals(True)
        self.hue.setValue(self.square.hue)
        self.hue.blockSignals(False)
        for spin, v in zip(self.rgb, [c.red(), c.green(), c.blue()]):
            spin.blockSignals(True)
            spin.setValue(v)
            spin.blockSignals(False)
        if not self.hex.hasFocus():
            self.hex.setText(c.name()[1:].upper())
        for i, b in enumerate(self.swatches):
            b.setChecked(i == self.target)
            b.setStyleSheet(
                f"background:{self.colors[i].name()};border:1px solid "
                + (accent_base() if i == self.target else "#777")
                + ";"
            )

    def set_color(self, c):
        self.colors[self.target] = c
        self.sync_controls()
        self.changed.emit(self.target, c)

    def set_hue(self, v):
        c = self.colors[self.target]
        self.square.hue = v
        self.set_color(QColor.fromHsv(v, max(1, c.hsvSaturation()), max(1, c.value())))

    def from_rgb(self):
        self.set_color(QColor(*(s.value() for s in self.rgb)))

    def from_hex(self):
        c = QColor("#" + self.hex.text())
        if c.isValid():
            self.set_color(c)
        else:
            self.sync_controls()
