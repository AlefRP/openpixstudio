"""Painel de ajustes: a lista vem do catálogo do motor, agrupada por finalidade.

Cada ajuste tem ícone próprio (assets/icons/adj-<id>.svg). Um ajuste novo no C
entra aqui sozinho; sem ícone desenhado, usa o genérico.
"""

from PySide6.QtCore import QSize, Qt, Signal
from PySide6.QtWidgets import QListWidget, QListWidgetItem

from ui.style import icon
from ui.translations import tr

ADJUSTMENT_GROUP = 0  # PX_FXG_ADJUST
# Título do grupo que começa em cada ajuste (os grupos seguem as seções do catálogo).
SECTION_TITLES = {
    "brightness_contrast": "TOM",
    "vibrance": "COR",
    "invert": "CONVERSÃO",
    "desaturate": "CORREÇÃO",
    "auto_tone": "AUTOMÁTICOS",
}
ROLE_COMMAND = Qt.ItemDataRole.UserRole
ROLE_ICON = Qt.ItemDataRole.UserRole + 1


class AdjustmentList(QListWidget):
    commandRequested = Signal(int)

    def __init__(self, catalog, *, light=False, parent=None):
        super().__init__(parent)
        self.setObjectName("adjustmentList")
        self.setIconSize(QSize(18, 18))
        self.setUniformItemSizes(False)
        self.setVerticalScrollMode(QListWidget.ScrollMode.ScrollPerPixel)
        self.light = light
        for effect in catalog:
            if effect["group"] != ADJUSTMENT_GROUP:
                continue
            title = SECTION_TITLES.get(effect["id"])
            title = tr(title) if title else title
            if title or (effect["section"] and self.count()):
                self._add_header(title or "OUTROS")
            name = "adj-" + effect["id"]
            item = QListWidgetItem(icon(name, light), tr(effect["label"]))
            item.setData(ROLE_COMMAND, effect["command"])
            item.setData(ROLE_ICON, name)
            item.setSizeHint(QSize(100, 28))
            item.setToolTip(tr(effect["label"])
                            + (tr("…  (abre com prévia)") if effect["params"] or effect["curves"] else ""))
            self.addItem(item)
        self.itemClicked.connect(self._clicked)

    def _add_header(self, title):
        item = QListWidgetItem(title)
        item.setFlags(Qt.ItemFlag.NoItemFlags)  # não seleciona nem recebe clique
        item.setSizeHint(QSize(100, 26 if self.count() == 0 else 32))
        item.setTextAlignment(Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignBottom)
        font = item.font()
        font.setPixelSize(10)
        font.setBold(True)
        item.setFont(font)
        self.addItem(item)

    def _clicked(self, item):
        command = item.data(ROLE_COMMAND)
        if command is not None and item.flags() & Qt.ItemFlag.ItemIsEnabled:
            self.commandRequested.emit(command)
        self.clearSelection()

    def set_light(self, light):
        self.light = light
        for row in range(self.count()):
            item = self.item(row)
            if item.data(ROLE_ICON):
                item.setIcon(icon(item.data(ROLE_ICON), light))

    def sync(self, enabled_commands):
        """Habilita só os ajustes que o motor permite agora (ex.: com documento aberto)."""
        for row in range(self.count()):
            item = self.item(row)
            command = item.data(ROLE_COMMAND)
            if command is None:
                continue
            flags = Qt.ItemFlag.ItemIsSelectable
            if command in enabled_commands:
                flags |= Qt.ItemFlag.ItemIsEnabled
            item.setFlags(flags)
