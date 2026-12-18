"""Controles de parâmetros descritos pelo catálogo nativo."""

from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QColor
from PySide6.QtWidgets import (
    QCheckBox,
    QColorDialog,
    QComboBox,
    QDoubleSpinBox,
    QHBoxLayout,
    QPushButton,
    QSlider,
    QSpinBox,
    QWidget,
)

from ui.themes import METRICS
from ui.translations import tr


class NumberControl(QWidget):
    """Deslizante + campo numérico para um parâmetro inteiro, decimal ou de ângulo."""

    changed = Signal(float)

    def __init__(self, param, value, parent=None):
        super().__init__(parent)
        self.low, self.high = param["min"], param["max"]
        integer = param["type"] in ("int", "angle")
        self.step = param["step"] or (1 if integer else (self.high - self.low) / 200)
        if integer:
            self.step = max(1, round(self.step))
        row = QHBoxLayout(self)
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(8)
        self.slider = QSlider(Qt.Orientation.Horizontal)
        self.slider.setRange(0, max(1, round((self.high - self.low) / self.step)))
        self.slider.setMinimumWidth(170)
        row.addWidget(self.slider, 1)
        if integer:
            self.spin = QSpinBox()
            self.spin.setSingleStep(int(self.step))
        else:
            self.spin = QDoubleSpinBox()
            decimals = 0
            while decimals < 4 and round(self.step * 10**decimals, 6) % 1:
                decimals += 1
            self.spin.setDecimals(decimals)
            self.spin.setSingleStep(self.step)
        self.spin.setRange(self.low, self.high)
        if param["unit"]:
            self.spin.setSuffix(" " + param["unit"])
        self.spin.setFixedWidth(92)
        row.addWidget(self.spin)
        self.set_value(value)
        self.slider.valueChanged.connect(self._from_slider)
        self.spin.valueChanged.connect(self._from_spin)

    def set_value(self, value):
        self.slider.blockSignals(True)
        self.spin.blockSignals(True)
        self.spin.setValue(value)
        self.slider.setValue(round((value - self.low) / self.step))
        self.slider.blockSignals(False)
        self.spin.blockSignals(False)

    def _from_slider(self, position):
        value = min(self.high, self.low + position * self.step)
        self.spin.blockSignals(True)
        self.spin.setValue(value)
        self.spin.blockSignals(False)
        self.changed.emit(float(value))

    def _from_spin(self, value):
        self.slider.blockSignals(True)
        self.slider.setValue(round((value - self.low) / self.step))
        self.slider.blockSignals(False)
        self.changed.emit(float(value))


class ColorControl(QPushButton):
    """Amostra clicável para um parâmetro de cor (valor 0xRRGGBB)."""

    changed = Signal(float)

    def __init__(self, value, parent=None):
        super().__init__(parent)
        self.setObjectName("colorControl")  # a regra geral de QPushButton pede 30 px
        self.setFixedSize(92, METRICS.segment)
        self.set_value(value)
        self.clicked.connect(self._choose)

    def set_value(self, value):
        self.color = QColor.fromRgb(int(value) & 0xFFFFFF)
        self.setStyleSheet(f"background:{self.color.name()};")
        self.setToolTip(self.color.name().upper())

    def _choose(self):
        color = QColorDialog.getColor(self.color, self, tr("Cor"))
        if color.isValid():
            self.set_value(color.rgb() & 0xFFFFFF)
            self.changed.emit(float(color.rgb() & 0xFFFFFF))


def param_control(param, value):
    """Cria o controle de um parâmetro. Devolve (widget, sinal de mudança, função que define o valor)."""
    kind = param["type"]
    if kind == "bool":
        control = QCheckBox()
        control.setChecked(bool(value))
        return control, control.toggled, lambda v: control.setChecked(bool(v))
    if kind == "choice":
        control = QComboBox()
        control.addItems(param["choices"].split("|"))
        control.setCurrentIndex(int(value))
        return control, control.currentIndexChanged, lambda v: control.setCurrentIndex(int(v))
    if kind == "color":
        control = ColorControl(value)
        return control, control.changed, control.set_value
    control = NumberControl(param, value)
    return control, control.changed, control.set_value


