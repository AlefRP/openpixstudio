"""Consulta de cores (especificacao/29): aplica uma tabela .cube à camada ativa.

O motor carrega e aplica a tabela; aqui ficam a escolha do arquivo, a intensidade e a
prévia na tela (a composição com a tabela, desenhada por cima do documento sem mudá-lo).
"""

from pathlib import Path

from PySide6.QtCore import Qt, QTimer
from PySide6.QtGui import QImage
from PySide6.QtWidgets import (
    QCheckBox,
    QDialog,
    QFileDialog,
    QHBoxLayout,
    QLabel,
    QPushButton,
    QSlider,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.features.content_aware import paintable

CUBE_FILTER = "Tabelas de cor (*.cube);;Todos os arquivos (*)"
PREVIEW_DELAY_MS = 60


class ColorLookupDialog(QDialog):
    """Intensidade e prévia; a tela mostra o resultado enquanto o diálogo está aberto."""

    def __init__(self, window, name, size):
        super().__init__(window)
        self.window = window
        self.setWindowTitle(tr("Consulta de cores"))
        self.setMinimumWidth(340)
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        outer.setSpacing(0)
        body = QWidget()
        column = QVBoxLayout(body)
        column.setContentsMargins(18, 16, 18, 14)
        column.setSpacing(10)
        title = QLabel(name)
        title.setObjectName("groupTitle")
        title.setToolTip(name)
        column.addWidget(title)
        info = QLabel(tr("Tabela 3D, {n} × {n} × {n}").format(n=size) if size > 0
                      else tr("Tabela 1D, {n} entradas").format(n=-size))
        info.setObjectName("settingHelp")
        column.addWidget(info)
        header = QHBoxLayout()
        label = QLabel(tr("Intensidade"))
        label.setObjectName("fieldLabel")
        self.value = QLabel()
        header.addWidget(label)
        header.addStretch(1)
        header.addWidget(self.value)
        column.addLayout(header)
        self.slider = QSlider(Qt.Orientation.Horizontal)
        self.slider.setRange(0, 100)
        self.slider.setValue(100)
        self.slider.setAccessibleName(tr("Intensidade da consulta de cores"))
        label.setBuddy(self.slider)
        column.addWidget(self.slider)
        self.preview_toggle = QCheckBox(tr("Prévia"))
        self.preview_toggle.setChecked(True)
        column.addWidget(self.preview_toggle)
        outer.addWidget(body)
        footer = QWidget()
        footer.setObjectName("dialogFooter")
        row = QHBoxLayout(footer)
        row.setContentsMargins(16, 12, 16, 12)
        row.addStretch(1)
        cancel = QPushButton(tr("Cancelar"))
        cancel.clicked.connect(self.reject)
        apply = QPushButton(tr("Aplicar"))
        apply.setObjectName("primary")
        apply.clicked.connect(self.accept)
        row.addWidget(cancel)
        row.addWidget(apply)
        outer.addWidget(footer)
        apply.setDefault(True)  # só depois de o botão pertencer ao diálogo; antes o Qt escolhe o primeiro
        self.apply_button = apply

        self.timer = QTimer(self)
        self.timer.setSingleShot(True)
        self.timer.setInterval(PREVIEW_DELAY_MS)
        self.timer.timeout.connect(self.update_preview)
        self.slider.valueChanged.connect(self._changed)
        self.preview_toggle.toggled.connect(self._changed)
        self._changed()

    def amount(self):
        return self.slider.value() / 100

    def _changed(self):
        self.value.setText(f"{self.slider.value()}%")
        self.timer.start()

    def update_preview(self):
        canvas = self.window.canvas
        doc = self.window.engine.state().get("doc")
        data = self.window.engine.lut_preview(self.amount()) if doc and self.preview_toggle.isChecked() else None
        canvas.override = (QImage(data, doc["w"], doc["h"], doc["w"] * 4, QImage.Format.Format_RGBA8888).copy()
                           if data else None)
        canvas.update()

    def done(self, result):
        self.timer.stop()
        super().done(result)


def install(window):
    engine = window.engine
    last = {"folder": ""}

    def color_lookup(path=None):
        if not window._resolve_transform():
            return False
        if path is None:
            path, _ = QFileDialog.getOpenFileName(window, tr("Consulta de cores"), last["folder"], tr(CUBE_FILTER))
            if not path:
                return False
        last["folder"] = str(Path(path).parent)
        size = engine.lut_load(str(path))
        if not size:  # o motor deixou o motivo na mensagem
            window.refresh()
            return False
        dialog = ColorLookupDialog(window, Path(path).name, size)
        window.color_lookup_dialog = dialog  # testes
        applied = False
        try:
            if dialog.exec():
                applied = engine.lut_apply(dialog.amount())
                if applied and window.recorder is not None:
                    window.recorder.record("effect.color_lookup", {"path": str(Path(path).resolve()),
                                                                   "amount": dialog.slider.value()})
        finally:
            window.canvas.override = None
            window.canvas.update()
            window.color_lookup_dialog = None
            dialog.deleteLater()
            engine.call("lut_clear")
        window.refresh()
        return applied

    window.color_lookup = color_lookup
    window.color_lookup_dialog = None
    window.add_action("Imagem/Ajustes", "image.color_lookup", "Consulta de cores (.cube)…", color_lookup,
                      enabled=paintable, separator=True)
