"""Barra de status (26 px, altura do design): à esquerda a camada ativa e o documento;
à direita a mensagem do motor e o zoom (clique ajusta à janela).

As medidas (altura, recuo e tamanho do texto) vêm da folha de estilos, que as lê de
ui/themes.py; aqui ficam só os textos e o estado."""

from PySide6.QtCore import Signal
from PySide6.QtWidgets import QStatusBar, QPushButton, QLabel
from ui.translations import tr, tr_message, tr_name


class DocumentStatusBar(QStatusBar):
    fitRequested = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setSizeGripEnabled(False)
        self.layer = QLabel()
        self.dimensions = QLabel()
        self.mode = QLabel()
        for label in (self.layer, self.dimensions, self.mode):
            self.addWidget(label)
        self.message = QLabel(tr("Pronto"))
        self.message.setObjectName("muted")
        self.addPermanentWidget(self.message)
        self.zoom = QPushButton("100%")
        self.zoom.setToolTip(tr("Ajustar à janela"))
        self.zoom.clicked.connect(self.fitRequested.emit)
        self.addPermanentWidget(self.zoom)

    def sync(self, state):
        document = state.get("doc")
        if document:
            layer = tr_name(document["layers"][document["active"]]["name"]) if document["layers"] else ""
            count = len(document["layers"])
            self.layer.setText(layer)
            self.layer.setToolTip((tr("Camada ativa · {n} camada") if count == 1
                                   else tr("Camada ativa · {n} camadas")).format(n=count))
            self.dimensions.setText(f'{document["w"]} × {document["h"]} px')
            self.mode.setText(tr("RGB · 8 bits"))
            self.zoom.setText(f'{document["zoom"] * 100:.0f}%')
        else:
            self.layer.setText(tr("Nenhum documento aberto"))
            self.layer.setToolTip("")
            self.dimensions.clear()
            self.mode.clear()
            self.zoom.setText("—")
        self.dimensions.setVisible(bool(document))
        self.mode.setVisible(bool(document))
        self.zoom.setEnabled(bool(document))
        message = tr_message(state.get("status"), state.get("status_format"), state.get("status_args") or [])
        self.message.setText(message or tr("Pronto"))
