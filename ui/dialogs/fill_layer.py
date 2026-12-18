"""Parâmetros de uma camada de preenchimento (cor sólida, degradê ou padrão); o motor gera os pixels."""

from PySide6.QtCore import QSize
from PySide6.QtGui import QColor
from PySide6.QtWidgets import (
    QCheckBox, QComboBox, QDialog, QDialogButtonBox, QDoubleSpinBox, QFormLayout, QLabel, QVBoxLayout,
)

from ui.translations import tr
from ui.components.gradient_editor import GradientEditor, two_colors
from ui.dialogs.basic_editing import ColorButton
from ui.native import FILL_GRADIENT, FILL_PATTERN, FILL_SOLID, GRADIENT_KINDS

TITLES = {FILL_SOLID: "Cor sólida", FILL_GRADIENT: "Preenchimento de degradê", FILL_PATTERN: "Preenchimento de padrão"}


def _rgb255(color):
    return tuple(round(max(0.0, min(1.0, value)) * 255) for value in color[:3])


def _unit(rgb, alpha):
    return [value / 255 for value in rgb] + [alpha]


class FillLayerDialog(QDialog):
    """Edita uma cópia da especificação; spec() devolve o resultado no formato do motor.

    `patterns` são os nomes da biblioteca e `pattern_icon(i)` a prévia de cada um;
    ao editar uma camada de padrão, a primeira opção mantém o padrão que ela já tem.
    """

    def __init__(self, parent, spec, *, editing=False, light=False, patterns=(), pattern_icon=None,
                 fg=(0, 0, 0), bg=(255, 255, 255)):
        super().__init__(parent)
        self._spec = dict(spec)
        kind = spec["kind"]
        title = tr(TITLES.get(kind, TITLES[FILL_SOLID]))
        self.setWindowTitle(tr("Editar {tipo}").format(tipo=title.lower()) if editing else title)
        self.setMinimumWidth(320 if kind == FILL_SOLID else 440)
        layout = QVBoxLayout(self)
        form = QFormLayout()
        self.color = self.gradient_editor = self.gradient = self.angle = self.scale = self.reverse = None
        self.pattern = None
        self._keep_pattern = False
        if kind == FILL_SOLID:
            self.color = ColorButton(_rgb255(spec["color"]), self)
            form.addRow(tr("Cor"), self.color)
        elif kind == FILL_GRADIENT:
            stops = spec.get("stops") or two_colors(spec["color"], spec["color2"])
            self.gradient_editor = GradientEditor(stops, light, fg, bg, self)
            form.addRow(self.gradient_editor)
            self.gradient = QComboBox()
            self.gradient.addItems([tr(kind) for kind in GRADIENT_KINDS])
            self.gradient.setCurrentIndex(spec["gradient"])
            form.addRow(tr("Estilo"), self.gradient)
            self.angle = QDoubleSpinBox()
            self.angle.setRange(-360, 360)
            self.angle.setSuffix(" °")
            self.angle.setValue(spec["angle"])
            self.angle.setToolTip(tr("0° vai da esquerda para a direita; 90°, de baixo para cima"))
            form.addRow(tr("Ângulo"), self.angle)
        else:
            self.pattern = QComboBox()
            self.pattern.setIconSize(QSize(24, 24))
            current = spec.get("pattern")
            if editing and current:
                self._keep_pattern = True
                self.pattern.addItem(tr("Padrão atual ({w} × {h} px)").format(w=current[0], h=current[1]))
            for index, name in enumerate(patterns):
                icon = pattern_icon(index) if pattern_icon else None
                if icon is not None:
                    self.pattern.addItem(icon, name)
                else:
                    self.pattern.addItem(name)
            chosen = spec.get("pattern_index", -1)
            if not self._keep_pattern and 0 <= chosen < len(patterns):
                self.pattern.setCurrentIndex(chosen)
            form.addRow(tr("Padrão"), self.pattern)
            if not self.pattern.count():
                hint = QLabel(tr("Defina um padrão em Editar > Definir padrão"))
                hint.setObjectName("muted")
                form.addRow(hint)
        if kind != FILL_SOLID:
            self.scale = QDoubleSpinBox()
            self.scale.setRange(10, 1000)
            self.scale.setSuffix(" %")
            self.scale.setValue(spec["scale"] * 100)
            form.addRow(tr("Escala"), self.scale)
        if kind == FILL_GRADIENT:
            self.reverse = QCheckBox(tr("Inverter"))
            self.reverse.setChecked(bool(spec["reverse"]))
            form.addRow("", self.reverse)
        layout.addLayout(form)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel)
        ok = buttons.button(QDialogButtonBox.StandardButton.Ok)
        ok.setText(tr("Aplicar"))
        ok.setObjectName("primary")
        ok.setEnabled(self.pattern is None or self.pattern.count() > 0)
        buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def spec(self):
        spec = dict(self._spec)
        spec.pop("pattern", None)  # só informativo no estado
        spec.setdefault("stops", [])
        if self.color is not None:
            spec["color"] = _unit(self.color.rgb(), spec["color"][3])
        if self.gradient_editor is not None:
            stops = self.gradient_editor.stops()
            spec["color"], spec["color2"] = stops[0][1:5], stops[-1][1:5]
            # duas paradas nas pontas cabem nas duas cores (o projeto continua legível na versão 4)
            spec["stops"] = [] if len(stops) == 2 and stops[0][0] == 0 and stops[1][0] == 1 else stops
            spec["gradient"] = self.gradient.currentIndex()
            spec["angle"] = self.angle.value()
            spec["reverse"] = self.reverse.isChecked()
        if self.scale is not None:
            spec["scale"] = self.scale.value() / 100
        if self.pattern is not None:
            index = self.pattern.currentIndex() - (1 if self._keep_pattern else 0)
            spec["pattern_index"] = index  # -1: mantém o padrão da camada
        return spec


def preview_color(spec):
    """Cor principal como QColor (para amostras em menus e testes)."""
    return QColor(*_rgb255(spec["color"]))
