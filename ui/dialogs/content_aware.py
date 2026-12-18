"""Escala sensível ao conteúdo (especificacao/24): tamanho novo do conteúdo da camada."""

from PySide6.QtWidgets import QCheckBox, QDialog, QFormLayout, QLabel, QSpinBox, QVBoxLayout

from ui.translations import tr
from ui.dialogs.basic_editing import _buttons

MAX_FACTOR = 2  # PX_SEAM_MAX_FACTOR (src/core/px_content.h)


class ContentScaleDialog(QDialog):
    """`size` = (largura, altura) do conteúdo; `values()` = (largura, altura, proteger)."""

    def __init__(self, parent, size, *, has_selection=False):
        super().__init__(parent)
        self.setWindowTitle(tr("Escala sensível ao conteúdo"))
        self.setMinimumWidth(340)
        width, height = size
        layout = QVBoxLayout(self)
        note = QLabel(tr("Conteúdo da camada: {w} × {h} px. As costuras de menos detalhe saem "
                         "(ou se repetem) primeiro; até o dobro por vez.").format(w=width, h=height))
        note.setObjectName("settingHelp")
        note.setWordWrap(True)
        layout.addWidget(note)
        form = QFormLayout()
        self.width = QSpinBox()
        self.width.setRange(1, width * MAX_FACTOR)
        self.width.setValue(width)
        self.width.setSuffix(" px")
        self.height = QSpinBox()
        self.height.setRange(1, height * MAX_FACTOR)
        self.height.setValue(height)
        self.height.setSuffix(" px")
        form.addRow(tr("Largura"), self.width)
        form.addRow(tr("Altura"), self.height)
        self.protect = QCheckBox(tr("Proteger a seleção"))
        self.protect.setToolTip(tr("As costuras evitam o que está selecionado"))
        self.protect.setEnabled(has_selection)
        self.protect.setChecked(has_selection)
        form.addRow(self.protect)
        layout.addLayout(form)
        _buttons(self, layout)

    def values(self):
        return self.width.value(), self.height.value(), self.protect.isChecked()
