"""Paleta de comandos (Ctrl+Shift+P): procura qualquer ação dos menus pelo nome.

Mostra "Menu › Submenu:" em tom apagado, o nome do comando com o trecho buscado
destacado e o atalho à direita, como no design. A busca ignora acentos e
maiúsculas. Só apresenta: quem executa é a própria QAction, que já carrega o
estado habilitado vindo do motor.
"""

import unicodedata

from PySide6.QtCore import QRect, QSize, Qt, QTimer
from PySide6.QtGui import QColor, QFont, QFontMetrics, QKeySequence
from PySide6.QtWidgets import (
    QFrame,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QStyle,
    QStyledItemDelegate,
    QVBoxLayout,
)

from ui.translations import tr
from ui.themes import tokens

ROLE_ACTION = Qt.ItemDataRole.UserRole
ROLE_CATEGORY = Qt.ItemDataRole.UserRole + 1
ROLE_SHORTCUT = Qt.ItemDataRole.UserRole + 2
ROLE_HIT = Qt.ItemDataRole.UserRole + 3  # (início, fim) do trecho buscado no nome
PALETTE_WIDTH = 620
VISIBLE_ROWS = 12
ROW_HEIGHT = 28


def fold(text):
    """Texto para comparar: sem acentos e em minúsculas ("Seleção" ~ "selecao")."""
    decomposed = unicodedata.normalize("NFD", text)
    return "".join(c for c in decomposed if not unicodedata.combining(c)).casefold()


def menu_commands(menus):
    """(categoria, nome, atalho, ação) de cada ação dos menus, sem repetir ações."""
    seen, out = set(), []
    for path, menu in menus.items():
        category = path.replace("/", " › ")
        for action in menu.actions():
            if action.isSeparator() or action.menu() is not None or id(action) in seen:
                continue
            label = action.text().replace("&", "")
            if not label:
                continue
            seen.add(id(action))
            shortcut = action.shortcut().toString(QKeySequence.SequenceFormat.NativeText)
            out.append((category, label, shortcut, action))
    return out


class CommandDelegate(QStyledItemDelegate):
    def __init__(self, palette):
        super().__init__(palette)
        self.palette_widget = palette

    def sizeHint(self, option, index):
        return QSize(option.rect.width(), ROW_HEIGHT)

    def paint(self, painter, option, index):
        t = tokens(self.palette_widget.light)
        painter.save()
        rect = option.rect.adjusted(0, 0, 0, 0)
        if option.state & QStyle.StateFlag.State_Selected:
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(QColor(t.selected))
            painter.drawRoundedRect(rect, 4, 4)
        enabled = bool(index.flags() & Qt.ItemFlag.ItemIsEnabled)
        font = QFont(option.font)
        metrics = QFontMetrics(font)
        x, base = rect.left() + 8, rect.center().y() + metrics.ascent() // 2 - 1
        category = index.data(ROLE_CATEGORY) + ":"
        painter.setFont(font)
        painter.setPen(QColor(t.muted))
        painter.drawText(x, base, category)
        x += metrics.horizontalAdvance(category) + 8
        label = index.data(Qt.ItemDataRole.DisplayRole)
        start, end = index.data(ROLE_HIT) or (0, 0)
        text_color = QColor(t.text if enabled else t.muted)
        shortcut = index.data(ROLE_SHORTCUT)
        right = rect.right() - 8 - (metrics.horizontalAdvance(shortcut) + 12 if shortcut else 0)
        for part, highlighted in ((label[:start], False), (label[start:end], True), (label[end:], False)):
            if not part:
                continue
            part_font = QFont(font)
            part_font.setBold(highlighted)
            part_metrics = QFontMetrics(part_font)
            part = part_metrics.elidedText(part, Qt.TextElideMode.ElideRight, max(0, right - x))
            painter.setFont(part_font)
            painter.setPen(QColor(t.link) if highlighted and enabled else text_color)
            painter.drawText(x, base, part)
            x += part_metrics.horizontalAdvance(part)
        if shortcut:
            painter.setFont(font)
            painter.setPen(QColor(t.muted))
            painter.drawText(QRect(rect.left(), rect.top(), rect.width() - 8, rect.height()),
                             Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter, shortcut)
        painter.restore()


class CommandPalette(QFrame):
    """Janela flutuante sob a barra de título; Esc ou clique fora fecha."""

    def __init__(self, menus, *, light=False, parent=None):
        super().__init__(parent, Qt.WindowType.Popup)
        self.setObjectName("commandPalette")
        self.menus = menus
        self.light = light
        self.setFrameShape(QFrame.Shape.NoFrame)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(6, 6, 6, 6)
        layout.setSpacing(6)
        self.query = QLineEdit()
        self.query.setPlaceholderText(tr("Digite o nome de um comando"))
        self.query.setAccessibleName(tr("Comando"))
        self.query.textChanged.connect(self._filter)
        self.query.installEventFilter(self)
        layout.addWidget(self.query)
        self.list = QListWidget()
        self.list.setObjectName("commandList")
        self.list.setItemDelegate(CommandDelegate(self))
        self.list.setUniformItemSizes(True)
        self.list.setFocusPolicy(Qt.FocusPolicy.NoFocus)
        self.list.itemClicked.connect(self._run)
        layout.addWidget(self.list)
        self._commands = []

    def set_light(self, light):
        self.light = light
        t = tokens(light)
        self.setStyleSheet(f"QFrame#commandPalette {{ background: {t.raised}; border: 1px solid {t.control_border}; }}")

    def open_over(self, window):
        """Centraliza logo abaixo da barra de título da janela e foca a busca."""
        self.set_light(self.light)
        self._commands = menu_commands(self.menus)
        width = min(PALETTE_WIDTH, int(window.width() * 0.94))
        top_left = window.mapToGlobal(window.rect().topLeft())
        height = 6 + 30 + 6 + VISIBLE_ROWS * ROW_HEIGHT + 6 + 6
        self.setGeometry(top_left.x() + (window.width() - width) // 2, top_left.y() + 40, width, height)
        self.query.clear()
        self._filter("")
        self.show()
        self.query.setFocus()

    def _filter(self, text):
        needle = fold(text.lstrip("> ").strip())
        self.list.clear()
        for category, label, shortcut, action in self._commands:
            folded = fold(label)
            at = folded.find(needle) if needle else -1
            if needle and at < 0 and needle not in fold(category + " " + label):
                continue
            item = QListWidgetItem(label)
            item.setData(ROLE_ACTION, action)
            item.setData(ROLE_CATEGORY, category)
            item.setData(ROLE_SHORTCUT, shortcut)
            item.setData(ROLE_HIT, (at, at + len(needle)) if at >= 0 else (0, 0))
            item.setToolTip(f"{category}: {label}")
            if not action.isEnabled():
                item.setFlags(item.flags() & ~Qt.ItemFlag.ItemIsEnabled)
            self.list.addItem(item)
        if self.list.count() == 0:
            item = QListWidgetItem(tr("Nenhum comando encontrado."))
            item.setData(ROLE_CATEGORY, "")
            item.setData(ROLE_SHORTCUT, "")
            item.setFlags(Qt.ItemFlag.NoItemFlags)
            self.list.addItem(item)
        self._select_first_enabled(0, 1)

    def _select_first_enabled(self, start, step):
        row = start
        while 0 <= row < self.list.count():
            if self.list.item(row).flags() & Qt.ItemFlag.ItemIsEnabled:
                self.list.setCurrentRow(row)
                return
            row += step

    def _run(self, item):
        action = item.data(ROLE_ACTION) if item else None
        if action is None or not action.isEnabled():
            return
        self.close()
        QTimer.singleShot(0, action.trigger)  # depois de o popup fechar: diálogos abrem sobre a janela

    def eventFilter(self, watched, event):
        if watched is self.query and event.type() == event.Type.KeyPress:
            key = event.key()
            if key in (Qt.Key.Key_Down, Qt.Key.Key_Up):
                step = 1 if key == Qt.Key.Key_Down else -1
                self._select_first_enabled(self.list.currentRow() + step, step)
                return True
            if key in (Qt.Key.Key_Return, Qt.Key.Key_Enter):
                self._run(self.list.currentItem())
                return True
            if key == Qt.Key.Key_Escape:
                self.close()
                return True
        return super().eventFilter(watched, event)
