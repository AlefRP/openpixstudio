"""Canais alfa, máscara rápida e pintura na máscara da camada (especificacao/17).

Salvar/Carregar seleção guardam e trazem seleções do documento; a máscara rápida
deixa o pincel pintar a própria seleção (o motor mostra o que está fora dela em
vermelho); "Pintar na máscara" manda o pincel para a máscara da camada ativa.
"""

from PySide6.QtWidgets import (
    QCheckBox, QComboBox, QDialog, QDialogButtonBox, QFormLayout, QInputDialog, QLineEdit, QVBoxLayout,
)

from ui.translations import tr
from ui import native

OPERATIONS = ("Substituir", "Adicionar", "Subtrair", "Interseção")


def _doc(state):
    return state.get("doc")


def _channels(state):
    doc = _doc(state)
    return doc.get("channels", []) if doc else []


class ChannelDialog(QDialog):
    """Salvar (channel novo ou existente + operação) ou carregar (canal, operação, inverter)."""

    def __init__(self, parent, channels, *, saving):
        super().__init__(parent)
        self.saving = saving
        self.setWindowTitle(tr("Salvar seleção") if saving else tr("Carregar seleção"))
        self.setMinimumWidth(320)
        layout = QVBoxLayout(self)
        form = QFormLayout()
        self.channel = QComboBox()
        if saving:
            self.channel.addItem(tr("Novo canal"))
        self.channel.addItems(channels)
        form.addRow(tr("Canal"), self.channel)
        self.name = QLineEdit()
        self.name.setPlaceholderText(tr("Alfa {n}").format(n=len(channels) + 1))
        self.name.setMaxLength(63)
        if saving:
            form.addRow(tr("Nome"), self.name)
        self.operation = QComboBox()
        rotulos = tuple(tr(name) for name in OPERATIONS)
        self.operation.addItems((tr("Nova seleção"),) + rotulos[1:] if not saving else rotulos)
        form.addRow(tr("Operação"), self.operation)
        self.invert = QCheckBox(tr("Inverter"))
        if not saving:
            form.addRow("", self.invert)
        layout.addLayout(form)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel)
        buttons.button(QDialogButtonBox.StandardButton.Ok).setObjectName("primary")
        buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)
        self.channel.currentIndexChanged.connect(self._sync)
        self._sync()

    def _sync(self):
        new = self.saving and self.channel.currentIndex() == 0
        self.name.setEnabled(new)
        self.operation.setEnabled(not new)

    def arguments(self):
        """Argumentos da chamada "channel" do motor: (op, índice, modo, inverter, nome)."""
        if self.saving:
            index = self.channel.currentIndex() - 1
            mode = native.SEL_REPLACE if index < 0 else self.operation.currentIndex()
            return native.CHANNEL_SAVE, index, mode, 0, self.name.text().strip()
        return (native.CHANNEL_LOAD, self.channel.currentIndex(), self.operation.currentIndex(),
                int(self.invert.isChecked()), None)


def install(window):
    engine = window.engine

    def channel_dialog(saving):
        if not window._resolve_transform():
            return
        dialog = ChannelDialog(window, _channels(window.data), saving=saving)
        try:
            if dialog.exec():
                engine.call("channel", *dialog.arguments())
                window.refresh()
        finally:
            dialog.deleteLater()

    def channel_choice(title):
        names = _channels(window.data)
        if not names:
            return None
        name, ok = QInputDialog.getItem(window, title, tr("Canal:"), names, 0, False)
        return names.index(name) if ok else None

    def delete_channel():
        index = channel_choice(tr("Excluir canal"))
        if index is not None:
            engine.call("channel", native.CHANNEL_DELETE, index, 0, 0, None)
            window.refresh()

    def rename_channel():
        index = channel_choice(tr("Renomear canal"))
        if index is None:
            return
        name, ok = QInputDialog.getText(window, tr("Renomear canal"), tr("Nome:"), text=_channels(window.data)[index])
        if ok and name.strip():
            engine.call("channel", native.CHANNEL_RENAME, index, 0, 0, name.strip())
            window.refresh()

    has_channels = lambda state: bool(_channels(state))  # noqa: E731
    window.add_action("Seleção", "channel.save", "Salvar seleção…", lambda: channel_dialog(True),
                      enabled=lambda state: bool(_doc(state) and _doc(state).get("selection")), separator=True)
    window.add_action("Seleção", "channel.load", "Carregar seleção…", lambda: channel_dialog(False),
                      enabled=has_channels)
    window.add_action("Seleção/Canais alfa", "channel.rename", "Renomear canal…", rename_channel,
                      enabled=has_channels)
    window.add_action("Seleção/Canais alfa", "channel.delete", "Excluir canal…", delete_channel,
                      enabled=has_channels)

    quick = window.add_action("Seleção", "selection.quick_mask", "Editar no modo máscara rápida",
                              lambda: None, shortcut="Q", enabled=lambda state: "doc" in state, separator=True)
    quick.setCheckable(True)
    quick.toggled.connect(lambda on: (engine.call("quick_mask", int(on)), window.refresh()))

    target = window.add_action("Camada/Máscara de camada", "mask.paint", "Pintar na máscara", lambda: None,
                               shortcut="Ctrl+\\",
                               enabled=lambda state: bool(_doc(state) and
                                                          _doc(state)["layers"][_doc(state)["active"]]["mask"]),
                               separator=True)
    target.setCheckable(True)
    target.toggled.connect(lambda on: (engine.call("paint_target", native.TARGET_MASK if on else native.TARGET_PIXELS),
                                       window.refresh()))

    def sync(state):
        doc = _doc(state)
        for action, value in ((quick, bool(doc and doc.get("quick_mask"))),
                              (target, bool(doc and doc.get("paint_target") == native.TARGET_MASK))):
            if action.isChecked() != value:
                action.blockSignals(True)
                action.setChecked(value)
                action.blockSignals(False)

    window.stateRefreshed.connect(sync)
