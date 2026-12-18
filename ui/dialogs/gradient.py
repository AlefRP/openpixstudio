"""Diálogo do editor de degradê da ferramenta Degradê (especificacao/19)."""

from PySide6.QtWidgets import QDialog, QDialogButtonBox, QVBoxLayout

from ui.translations import tr
from ui.components.gradient_editor import GradientEditor


class GradientDialog(QDialog):
    """Edita as paradas da ferramenta. `result_stops()` é [] quando a escolha foi
    voltar às cores da frente e do fundo (acompanham as cores atuais)."""

    def __init__(self, parent, stops, light, fg, bg):
        super().__init__(parent)
        self.setWindowTitle(tr("Editor de degradê"))
        self.setMinimumWidth(440)
        self._default = False
        layout = QVBoxLayout(self)
        self.editor = GradientEditor(stops, light, fg, bg, self)
        layout.addWidget(self.editor)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel)
        ok = buttons.button(QDialogButtonBox.StandardButton.Ok)
        ok.setText(tr("Aplicar"))
        ok.setObjectName("primary")
        buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
        reset = buttons.addButton(tr("Usar frente → fundo"), QDialogButtonBox.ButtonRole.ResetRole)
        reset.setToolTip(tr("Volta às cores da frente e do fundo, que acompanham as cores escolhidas"))
        reset.clicked.connect(self._use_default)
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def _use_default(self):
        self._default = True
        self.accept()

    def result_stops(self):
        return [] if self._default else self.editor.stops()
