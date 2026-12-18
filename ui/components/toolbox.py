"""Caixa de ferramentas: grupos com submenu (a "setinha"), cores de frente/fundo e troca.

Como nos editores de imagem, cada botão representa um grupo de ferramentas que
dividem o atalho (M, L, B, G, U…). O botão mostra a última ferramenta usada do
grupo; o triângulo no canto indica que há outras. Segurar o botão, clicar com o
botão direito ou clicar no triângulo abre o submenu do grupo. Repetir o atalho
alterna dentro do grupo (isso é do motor: tool_for_key).

A ferramenta ativa tem fundo no destaque suave (accent-soft) e ícone no vermelho
Alpha, como no design; sob o mouse o fundo é neutro e o ícone ganha a cor do texto.
Ações da interface (Texto) ocupam um lugar reservado em TOOL_LAYOUT.
"""

from PySide6.QtCore import QPointF, QSize, Qt, Signal
from PySide6.QtGui import QColor, QKeySequence, QPainter, QPolygonF, QShortcut
from PySide6.QtWidgets import (
    QButtonGroup,
    QFrame,
    QGridLayout,
    QMenu,
    QPushButton,
    QToolButton,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.components.common import tool_button
from ui.native import (
    TOOLS,
    TOOL_BG_ERASER,
    TOOL_BLUR,
    TOOL_BURN,
    TOOL_CLONE,
    TOOL_COLOR_REPLACE,
    TOOL_DIRECT_SELECT,
    TOOL_DODGE,
    TOOL_HEAL,
    TOOL_HISTORY_BRUSH,
    TOOL_MAGIC_ERASER,
    TOOL_MAGNETIC_LASSO,
    TOOL_PATCH,
    TOOL_PATTERN_STAMP,
    TOOL_PEN,
    TOOL_POLYGON_LASSO,
    TOOL_QUICK_SELECT,
    TOOL_RED_EYE,
    TOOL_SHAPE_ELLIPSE,
    TOOL_SHAPE_LINE,
    TOOL_SHAPE_POLYGON,
    TOOL_SHAPE_RECT,
    TOOL_SHARPEN,
    TOOL_SMUDGE,
    TOOL_SPONGE,
    TOOL_SPOT_HEAL,
)
from ui.style import icon
from ui.themes import METRICS, SPACE, RADIUS, tokens

SEPARATOR = None
# Ordem da barra: grupos (índices de TOOLS), nome de uma ação da interface ou separador.
TOOL_LAYOUT = (
    (0,),  # Mover
    (1, 2),  # Seleção retangular / elíptica
    (3, TOOL_POLYGON_LASSO, TOOL_MAGNETIC_LASSO),  # Laço / poligonal / magnético
    (TOOL_QUICK_SELECT, 4),  # Seleção rápida / Varinha mágica
    (5,),  # Cortar
    (6,),  # Conta-gotas
    SEPARATOR,
    (7, 8, TOOL_COLOR_REPLACE),  # Pincel / Lápis / Substituição de cor
    (9, TOOL_BG_ERASER, TOOL_MAGIC_ERASER),  # Borrachas
    (10, 11),  # Balde / Degradê
    (TOOL_SPOT_HEAL, TOOL_HEAL, TOOL_PATCH, TOOL_RED_EYE),  # Recuperação
    (TOOL_CLONE, TOOL_PATTERN_STAMP),  # Carimbo / Carimbo de padrão
    (TOOL_HISTORY_BRUSH,),  # Pincel do histórico
    (TOOL_BLUR, TOOL_SHARPEN, TOOL_SMUDGE),  # Desfoque / Nitidez / Borrar
    (TOOL_DODGE, TOOL_BURN, TOOL_SPONGE),  # Superexposição / Subexposição / Esponja
    SEPARATOR,
    (TOOL_PEN, TOOL_DIRECT_SELECT),  # Caneta / Seleção direta
    "Texto",  # registrado por ui/features/text.py
    (TOOL_SHAPE_RECT, TOOL_SHAPE_ELLIPSE, TOOL_SHAPE_LINE, TOOL_SHAPE_POLYGON),  # Forma
    SEPARATOR,
    (12,),  # Mão
    (13,),  # Zoom
)

# Medidas do design (ui/themes.py): faixa de 48 px, botão de 34 × 32 com folga de 2,
# separador de 20 × 1 px com 6 px de respiro em cima e embaixo.
BUTTON_W, BUTTON_H, BUTTON_GAP = METRICS.tool_w, METRICS.tool_h, SPACE.x1 // 2
SEPARATOR_H = 2 * (SPACE.x2 - 2) + METRICS.hairline
CORNER = 11  # lado, em px, da área do triângulo que abre o submenu com um clique
COLUMN_WIDTH = METRICS.toolbox
SWAP_H = 22
CHIPS_W = CHIPS_H = METRICS.tool_w
CHIP = SPACE.x4 + SPACE.x1  # 20 px: quadrado de cor de frente/fundo
FOOTER_H = CHIPS_H + BUTTON_GAP + SWAP_H  # cores + trocar


class ToolSeparator(QWidget):
    """Divisória entre grupos: uma linha de 20 × 1 px centrada, com respiro de 6 px."""

    def __init__(self, compact=False, parent=None):
        super().__init__(parent)
        self.setFixedHeight(SEPARATOR_H if not compact else SPACE.x1)
        column = QVBoxLayout(self)
        column.setContentsMargins(0, 0, 0, 0)
        line = QFrame()
        line.setObjectName("hairline")
        line.setFixedSize(METRICS.separator, METRICS.hairline)
        column.addWidget(line, 0, Qt.AlignmentFlag.AlignCenter)


class ToolGroupButton(QToolButton):
    """Um grupo de ferramentas. Clique escolhe a ferramenta mostrada; o submenu, as outras."""

    toolPicked = Signal(int)

    def __init__(self, members, *, light=False, parent=None):
        super().__init__(parent)
        self.setObjectName("tool")
        self.members = tuple(members)
        self.light = light
        self.current = self.members[0]
        self.setCheckable(True)
        self.setFixedSize(BUTTON_W, BUTTON_H)
        self.setIconSize(QSize(METRICS.icon, METRICS.icon))
        self.setProperty("iconQuiet", True)
        self.clicked.connect(lambda: self.toolPicked.emit(self.current))
        self.group_menu = None
        if len(self.members) > 1:
            self.group_menu = QMenu(self)
            for index in self.members:
                name, _, key = TOOLS[index]
                action = self.group_menu.addAction(f"{tr(name)}\t{key}")  # \t: só o texto do atalho
                action.setCheckable(True)
                action.setData(index)
                action.triggered.connect(lambda checked=False, i=index: self.toolPicked.emit(i))
            self.setMenu(self.group_menu)
            self.setPopupMode(QToolButton.ToolButtonPopupMode.DelayedPopup)  # segurar abre o submenu
        self.set_light(light)
        self.set_current(self.current)

    def set_current(self, index):
        self.current = index
        name, symbol, key = TOOLS[index]
        self.setProperty("iconName", symbol)
        self.setIcon(icon(symbol, self.light, True))
        others = len(self.members) - 1
        hint = "\n" + (tr("Segure ou clique com o botão direito: mais {n} ferramenta") if others == 1
                       else tr("Segure ou clique com o botão direito: mais {n} ferramentas")).format(
            n=others) if others else ""
        self.setToolTip(f"{tr(name)} ({key}){hint}")
        self.setAccessibleName(tr(name))
        if self.group_menu:
            for action in self.group_menu.actions():
                action.setChecked(action.data() == index)

    def set_light(self, light):
        self.light = light
        self.setIcon(icon(TOOLS[self.current][1], light, True))
        if self.group_menu:
            for action in self.group_menu.actions():
                action.setIcon(icon(TOOLS[action.data()][1], light))
        self.update()

    def open_group(self):
        if self.group_menu:
            self.showMenu()

    def mousePressEvent(self, event):
        corner = self.width() - CORNER <= event.position().x() and self.height() - CORNER <= event.position().y()
        if self.group_menu and event.button() == Qt.MouseButton.LeftButton and corner:
            self.open_group()
            event.accept()
            return
        super().mousePressEvent(event)

    def contextMenuEvent(self, event):
        if self.group_menu:
            self.open_group()
            event.accept()

    def paintEvent(self, event):
        super().paintEvent(event)
        t = tokens(self.light)
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen)
        if self.group_menu:  # setinha de 3 px no canto: há outras ferramentas no grupo
            glyph = QColor(t.accent if self.isChecked() else (t.strong if self.underMouse() else t.muted))
            glyph.setAlphaF(0.55)  # o design apaga a setinha sobre a cor do ícone
            p.setBrush(glyph)
            w, h = self.width(), self.height()
            edge, inset = 3, 3
            p.drawPolygon(QPolygonF([
                QPointF(w - inset, h - inset - edge),
                QPointF(w - inset, h - inset),
                QPointF(w - inset - edge, h - inset),
            ]))


class ToolPalette(QFrame):
    toolRequested = Signal(int)
    foregroundRequested = Signal()
    backgroundRequested = Signal()
    swapRequested = Signal()

    def __init__(self, *, light=False, parent=None):
        super().__init__(parent)
        self.setObjectName("toolbox")
        self.light = light
        layout = QVBoxLayout(self)
        side = (METRICS.toolbox - BUTTON_W) // 2
        layout.setContentsMargins(side, SPACE.x2, side, SPACE.x2 + 2)
        layout.setSpacing(BUTTON_GAP)
        grid_widget = QWidget()
        self.grid = QGridLayout(grid_widget)
        self.grid.setContentsMargins(0, 0, 0, 0)
        self.grid.setSpacing(BUTTON_GAP)
        self.group = QButtonGroup(self)
        self.group.setExclusive(True)
        self.group_buttons = []
        self.extra_buttons = {}
        self._slots = []  # botões, nomes de ação ainda sem botão ou SEPARATOR, na ordem da barra
        for entry in TOOL_LAYOUT:
            if entry is SEPARATOR or isinstance(entry, str):
                self._slots.append(entry)
                continue
            button = ToolGroupButton(entry, light=light)
            button.toolPicked.connect(self.toolRequested.emit)
            self.group.addButton(button)
            self.group_buttons.append(button)
            self._slots.append(button)
        self._spacers = []
        layout.addWidget(grid_widget, 0, Qt.AlignmentFlag.AlignHCenter)
        layout.addStretch()
        layout.addWidget(self._color_chips(), 0, Qt.AlignmentFlag.AlignHCenter)
        self.swap = tool_button("arrow-left-right", tr("Trocar cores de frente e fundo (X)"), self.swapRequested.emit, light=light, quiet=True)
        self.swap.setFixedSize(METRICS.icon_button, SWAP_H)
        self.swap.setIconSize(QSize(METRICS.icon_small, METRICS.icon_small))
        layout.addWidget(self.swap, 0, Qt.AlignmentFlag.AlignHCenter)
        self._columns = None
        self._relayout()

    # ---- cores ----

    def _color_chips(self):
        """Quadrados sobrepostos: frente em cima à esquerda, fundo embaixo à direita."""
        box = QWidget()
        box.setFixedSize(CHIPS_W, CHIPS_H)
        self.background = QPushButton(box)
        self.background.setGeometry(CHIPS_W - CHIP, CHIPS_H - CHIP, CHIP, CHIP)
        self.background.setToolTip(tr("Cor de fundo"))
        self.background.setAccessibleName(tr("Cor de fundo"))
        self.background.clicked.connect(self.backgroundRequested.emit)
        self.foreground = QPushButton(box)
        self.foreground.setGeometry(0, 0, CHIP, CHIP)
        self.foreground.setToolTip(tr("Cor de frente"))
        self.foreground.setAccessibleName(tr("Cor de frente"))
        self.foreground.clicked.connect(self.foregroundRequested.emit)
        for chip in (self.background, self.foreground):
            chip.setCursor(Qt.CursorShape.PointingHandCursor)
        self._fg, self._bg = QColor(0, 0, 0), QColor(255, 255, 255)
        self._paint_chips()
        return box

    def _paint_chips(self):
        t = tokens(self.light)
        # Quadrados do design: raio 5, contorno fino e um anel na cor da barra para
        # separar o de frente do de fundo onde eles se sobrepõem.
        for chip, fill in ((self.background, self._bg), (self.foreground, self._fg)):
            chip.setStyleSheet(
                f"QPushButton {{ background: {fill.name()}; border: {METRICS.accent_bar}px solid {t.shell};"
                f" border-radius: {RADIUS.control}px; padding: 0; }}"
            )

    # ---- ações da interface ----

    def add_action_button(self, name, symbol, callback=None, shortcut=None, *, action=None):
        """Add a desktop action beside native tools without inventing a native ToolId.

        Pass a registered QAction via action= to share shortcut/enabled state with
        the menu. A name reserved in TOOL_LAYOUT (e.g. "Texto") takes that place;
        other names go to the end of the bar.
        """
        if name in self.extra_buttons:
            raise ValueError(f"Tool action already registered: {name}")
        tooltip = name + (f" ({shortcut})" if shortcut else "")
        button = tool_button(symbol, tooltip, light=self.light, quiet=True)
        button.setObjectName("tool")
        if action is not None:
            # O ícone fica na própria ação: o botão copia a ação sempre que ela muda
            # (habilitar/desabilitar), e um ícone posto só no botão se perderia.
            action.setIcon(icon(symbol, self.light, True))
            action.setProperty("iconName", symbol)
            action.setProperty("iconQuiet", True)
            action.setToolTip(tooltip)
            button.setDefaultAction(action)
        elif callback is not None:
            button.clicked.connect(lambda checked=False: callback())
            if shortcut:
                key = QShortcut(QKeySequence(shortcut), button)
                key.activated.connect(callback)
        else:
            raise ValueError("Provide an action or callback for the tool button")
        button.setFixedSize(BUTTON_W, BUTTON_H)
        self.extra_buttons[name] = button
        if name in self._slots:
            self._slots[self._slots.index(name)] = button
        else:
            self._slots.append(button)
        self._columns = None
        self._relayout()
        return button

    # ---- uma coluna; duas quando a altura não comporta ----

    def _one_column_height(self):
        buttons = sum(1 for slot in self._slots if isinstance(slot, QWidget))
        separators = sum(1 for slot in self._slots if slot is SEPARATOR)
        margins = self.contentsMargins().top() + self.contentsMargins().bottom() + 16
        return buttons * (BUTTON_H + BUTTON_GAP) + separators * (SEPARATOR_H + BUTTON_GAP) + FOOTER_H + margins

    def adapt_height(self, height=None):
        """Kept for callers that resize the window; the palette also adapts on its own resize."""
        self._relayout()

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self._relayout()

    def _relayout(self):
        height = self.height()
        columns = 2 if 0 < height < self._one_column_height() else 1
        if columns == self._columns:
            return
        self._columns = columns
        while self.grid.count():
            self.grid.takeAt(0)
        for spacer in self._spacers:
            spacer.deleteLater()
        self._spacers = []
        row = column = 0
        for slot in self._slots:
            if isinstance(slot, str):  # ação reservada que ainda não foi registrada
                continue
            if slot is SEPARATOR:
                if column:
                    row, column = row + 1, 0
                spacer = ToolSeparator(compact=columns != 1)
                self._spacers.append(spacer)
                self.grid.addWidget(spacer, row, 0, 1, columns)
                row += 1
                continue
            self.grid.addWidget(slot, row, column)
            column += 1
            if column == columns:
                row, column = row + 1, 0
        self.setFixedWidth(COLUMN_WIDTH if columns == 1 else COLUMN_WIDTH + BUTTON_W + BUTTON_GAP)

    # ---- estado ----

    def button_for(self, tool):
        return next((b for b in self.group_buttons if tool in b.members), None)

    def set_light(self, light):
        self.light = light
        for button in self.group_buttons:
            button.set_light(light)
        self._paint_chips()

    def sync(self, state):
        button = self.button_for(state["tool"])
        if button is not None:
            button.set_current(state["tool"])
            button.setChecked(True)
        fg, bg = QColor(*state["fg"]), QColor(*state["bg"])
        if (fg, bg) != (self._fg, self._bg):
            self._fg, self._bg = fg, bg
            self._paint_chips()
