"""Refinar seleção (especificacao/24): faixa da borda, suavizar, difusão, contraste e deslocar.

Cada mudança chama `on_change(opções, amostrar_todas, vista)`, juntando as que
chegarem em 60 ms (o filtro guiado refaz a faixa inteira); quem abre decide o
que é prévia e o que é gravar.
"""

from PySide6.QtCore import QTimer
from PySide6.QtWidgets import QCheckBox, QComboBox, QDialog, QGridLayout, QLabel, QVBoxLayout

from ui.translations import tr
from ui.components.effect_controls import NumberControl
from ui.dialogs.basic_editing import _buttons
from ui.native import REFINE_OUTPUTS, REFINE_VIEWS

FIELDS = (
    ("radius", "Raio da borda", 0, 250, "px", "Faixa em volta da borda em que a seleção segue a imagem"),
    ("smooth", "Suavizar", 0, 100, "", "Tira o serrilhado do contorno"),
    ("feather", "Difusão", 0, 250, "px", "Borda gradual"),
    ("contrast", "Contraste", 0, 100, "%", "Transição mais firme"),
    ("shift", "Deslocar borda", -100, 100, "px", "Para fora (+) ou para dentro (−)"),
)


class RefineSelectionDialog(QDialog):
    def __init__(self, parent, *, on_change=None, values=None):
        super().__init__(parent)
        self.setWindowTitle(tr("Refinar seleção"))
        self.setMinimumWidth(520)
        self._on_change = on_change
        self._values = {key: 0.0 for key, *_ in FIELDS}
        self._values.update(values or {})
        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.setInterval(60)
        self._timer.timeout.connect(self.flush)
        layout = QVBoxLayout(self)
        grid = QGridLayout()
        grid.setHorizontalSpacing(12)
        grid.setVerticalSpacing(10)
        grid.setColumnStretch(1, 1)
        self.view = QComboBox()
        self.view.addItems([tr(v) for v in REFINE_VIEWS])
        self.view.setCurrentIndex(1)
        self.view.currentIndexChanged.connect(self._changed)
        grid.addWidget(QLabel(tr("Visualizar")), 0, 0)
        grid.addWidget(self.view, 0, 1)
        self.controls = {}
        for row, (key, label, low, high, unit, tip) in enumerate(FIELDS, start=1):
            label, tip = tr(label), tr(tip)
            control = NumberControl({"type": "int", "min": low, "max": high, "step": 1, "unit": unit},
                                    round(self._values[key]))
            control.setToolTip(tip)
            control.setAccessibleName(label)
            control.changed.connect(lambda value, k=key: self._set(k, value))
            self.controls[key] = control
            text = QLabel(label)
            text.setBuddy(control)
            grid.addWidget(text, row, 0)
            grid.addWidget(control, row, 1)
        row = len(FIELDS) + 1
        self.sample_all = QCheckBox(tr("Amostrar todas as camadas"))
        self.sample_all.setToolTip(tr("A borda segue a imagem composta, não só a camada ativa"))
        self.sample_all.toggled.connect(self._changed)
        grid.addWidget(self.sample_all, row, 1)
        self.output = QComboBox()
        self.output.addItems([tr(v) for v in REFINE_OUTPUTS])
        grid.addWidget(QLabel(tr("Saída")), row + 1, 0)
        grid.addWidget(self.output, row + 1, 1)
        layout.addLayout(grid)
        note = QLabel(tr("Prévia ao vivo na tela. OK grava um estado no histórico; Cancelar volta à seleção de antes."))
        note.setObjectName("settingHelp")
        note.setWordWrap(True)
        layout.addWidget(note)
        _buttons(self, layout)

    def options(self):
        return dict(self._values)

    def set_value(self, key, value):
        """Testes e automação: muda um valor como o controle faria."""
        self.controls[key].set_value(value)
        self._set(key, value)

    def flush(self):
        if self._timer.isActive():
            self._timer.stop()
        if self._on_change:
            self._on_change(self.options(), self.sample_all.isChecked(), self.view.currentIndex())

    def _set(self, key, value):
        self._values[key] = float(value)
        self._changed()

    def _changed(self, *_):
        if self._on_change and not self._timer.isActive():
            self._timer.start()
