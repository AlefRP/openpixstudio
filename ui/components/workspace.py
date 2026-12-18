"""Document tabs, canvas and the welcome screen; the tool palette lives in toolbox.py."""

from datetime import date, datetime
from pathlib import Path

from PySide6.QtCore import QRectF, QSize, Qt, Signal, QSignalBlocker
from PySide6.QtGui import QColor, QIcon, QPainter
from PySide6.QtWidgets import (
    QAbstractItemView,
    QFrame,
    QHBoxLayout,
    QHeaderView,
    QLabel,
    QLineEdit,
    QPushButton,
    QStackedWidget,
    QTabBar,
    QTreeWidget,
    QTreeWidgetItem,
    QVBoxLayout,
    QWidget,
)
from ui.translations import tr, tr_name
from ui import brand
from ui.components.canvas_gl import make_canvas
from ui.components.toolbox import ToolPalette
from ui.native import CMD
from ui.style import icon, tracked_font
from ui.themes import METRICS, SPACE, tokens

# Tela inicial do design: barra lateral com Novo/Abrir e navegação, e à direita o
# nome do programa com a tabela de arquivos recentes.
SIDEBAR_ACTIONS = (
    ("Novo…", "NEW", True),
    ("Abrir…", "OPEN", False),
)
RECENT_COLUMNS = (
    ("Nome", 38, Qt.AlignmentFlag.AlignLeft),
    ("Pasta", 32, Qt.AlignmentFlag.AlignLeft),
    ("Modificado", 16, Qt.AlignmentFlag.AlignLeft),
    ("Tamanho", 14, Qt.AlignmentFlag.AlignRight),
)
RECENT_SHOWN = 12
WEEKDAYS = ("segunda-feira", "terça-feira", "quarta-feira", "quinta-feira",
            "sexta-feira", "sábado", "domingo")
MONTHS = ("jan.", "fev.", "mar.", "abr.", "maio", "jun.",
          "jul.", "ago.", "set.", "out.", "nov.", "dez.")


def _transparent(label):
    label.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
    return label


def human_size(size):
    """Tamanho do arquivo como o design mostra: 212 KB, 8,4 MB, 1,2 GB."""
    for limit, unit in ((1024 ** 3, "GB"), (1024 ** 2, "MB"), (1024, "KB")):
        if size >= limit:
            value = size / limit
            text = f"{value:.1f}" if value < 100 else f"{value:.0f}"
            return text.replace(".", ",") + f" {unit}"
    return f"{size} B"


def human_time(stamp):
    """Data como o design mostra: hoje com a hora, ontem, o dia da semana, ou a data."""
    when = datetime.fromtimestamp(stamp)
    today = date.today()
    days = (today - when.date()).days
    if days <= 0:
        return f"hoje, {when:%H:%M}"
    if days == 1:
        return "ontem"
    if days < 7:
        return WEEKDAYS[when.weekday()]
    return f"{when.day} de {MONTHS[when.month - 1]}"


class SidebarItem(QPushButton):
    """Item de navegação da barra lateral: ícone, rótulo e, quando ativo, fundo
    neutro com uma barra no destaque à esquerda."""

    def __init__(self, text, symbol, parent=None):
        super().__init__(text, parent)
        self.setObjectName("sidebarItem")
        self.setCheckable(True)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.setFixedHeight(METRICS.home_row)
        self.setIcon(QIcon())
        self.symbol = symbol
        self._light = False
        self.setIconSize(QSize(METRICS.icon, METRICS.icon))

    def set_light(self, light):
        self._light = light
        self.setIcon(icon(self.symbol, light, True))
        self.update()

    def paintEvent(self, event):
        super().paintEvent(event)
        if not self.isChecked():
            return
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.setPen(Qt.PenStyle.NoPen)
        painter.setBrush(QColor(tokens(self._light).accent))
        inset = SPACE.x2 - 1
        painter.drawRoundedRect(
            QRectF(0, inset, METRICS.accent_bar, self.height() - 2 * inset),
            METRICS.accent_bar / 2, METRICS.accent_bar / 2,
        )


class WelcomePage(QWidget):
    commandRequested = Signal(int)
    presetRequested = Signal(int, int)  # mantido: o diálogo Novo documento ainda o usa
    recentRequested = Signal(str)
    paletteRequested = Signal()

    def __init__(self, *, light=False, parent=None):
        super().__init__(parent)
        self.setObjectName("welcome")
        self.light = light
        self.recent_paths = []
        row = QHBoxLayout(self)
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(0)
        row.addWidget(self._sidebar())
        row.addWidget(self._content(), 1)
        self.set_light(light)

    # ---- barra lateral ----

    def _sidebar(self):
        side = QWidget()
        side.setObjectName("homeSidebar")
        side.setFixedWidth(METRICS.home_sidebar)
        column = QVBoxLayout(side)
        column.setContentsMargins(SPACE.x4, SPACE.x6 - SPACE.x1, SPACE.x4, SPACE.x4)
        column.setSpacing(0)

        actions = QVBoxLayout()
        actions.setSpacing(SPACE.x2)
        for label, command, primary in SIDEBAR_ACTIONS:
            label = tr(label)
            button = QPushButton(label)
            button.setFixedHeight(METRICS.home_row)
            button.setCursor(Qt.CursorShape.PointingHandCursor)
            if primary:
                button.setObjectName("primary")
            button.clicked.connect(lambda checked=False, c=command: self.commandRequested.emit(CMD[c]))
            actions.addWidget(button)
        column.addLayout(actions)

        column.addSpacing(SPACE.x4 + 2)
        column.addWidget(self._hairline())
        column.addSpacing(SPACE.x3)

        self.nav_items = []
        nav = QVBoxLayout()
        nav.setSpacing(SPACE.x1 // 2)
        home = SidebarItem(tr("Início"), "house")
        home.setChecked(True)
        home.setToolTip(tr("Tela inicial"))
        nav.addWidget(home)
        learn = SidebarItem(tr("Aprender"), "graduation-cap")
        learn.setToolTip(tr("Atalhos de teclado"))
        # "Aprender" abre a lista de atalhos, que é a ajuda que o programa tem hoje.
        learn.clicked.connect(
            lambda: (learn.setChecked(False), self.commandRequested.emit(CMD["SHORTCUTS"]))
        )
        nav.addWidget(learn)
        self.nav_items = [home, learn]
        column.addLayout(nav)
        column.addStretch(1)
        return side

    @staticmethod
    def _hairline():
        line = QFrame()
        line.setObjectName("hairline")
        line.setFixedHeight(METRICS.hairline)
        return line

    # ---- conteúdo: nome do programa e recentes ----

    def _content(self):
        page = QWidget()
        page.setObjectName("welcome")
        outer = QVBoxLayout(page)
        outer.setContentsMargins(SPACE.x8 + SPACE.x6, SPACE.x8 + SPACE.x2, SPACE.x8 + SPACE.x6, 0)
        outer.setSpacing(0)
        self.content = QWidget()
        self.content.setMaximumWidth(METRICS.home_content)
        column = QVBoxLayout(self.content)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(0)

        title = QLabel(brand.APP_NAME)
        title.setObjectName("homeTitle")
        tracked_font(title, -1)  # −1% entre letras, como no design
        column.addWidget(title)
        column.addSpacing(SPACE.x6 - SPACE.x1)
        column.addWidget(self._hairline())
        column.addSpacing(SPACE.x6 + SPACE.x1)

        head = QHBoxLayout()
        head.setContentsMargins(0, 0, 0, 0)
        heading = QLabel(tr("Recentes"))
        heading.setObjectName("homeSection")
        head.addWidget(heading)
        head.addStretch(1)
        self.filter = QLineEdit()
        self.filter.setPlaceholderText(tr("Filtrar arquivos recentes"))
        self.filter.setAccessibleName(tr("Filtrar arquivos recentes"))
        self.filter.setFixedWidth(METRICS.filter_field)
        self.filter.setClearButtonEnabled(True)
        self.filter.textChanged.connect(self._apply_filter)
        head.addWidget(self.filter)
        column.addLayout(head)
        column.addSpacing(SPACE.x3 - 2)

        self.recent = QTreeWidget()
        self.recent.setObjectName("recentTable")
        self.recent.setRootIsDecorated(False)
        self.recent.setUniformRowHeights(True)
        self.recent.setAllColumnsShowFocus(True)
        self.recent.setFrameShape(QFrame.Shape.NoFrame)
        self.recent.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)
        self.recent.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.recent.setIconSize(QSize(METRICS.icon, METRICS.icon))
        self.recent.setHeaderLabels([tr(name) for name, _, _ in RECENT_COLUMNS])
        self.recent.header().setStretchLastSection(False)
        self.recent.header().setSectionResizeMode(QHeaderView.ResizeMode.Fixed)
        self.recent.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        for index, (_, _, align) in enumerate(RECENT_COLUMNS):
            self.recent.headerItem().setTextAlignment(index, align | Qt.AlignmentFlag.AlignVCenter)
        self.recent.itemActivated.connect(self._open_recent)
        self.recent.itemDoubleClicked.connect(self._open_recent)
        column.addWidget(self.recent)

        self.hint = QLabel(tr("Arraste imagens para esta janela para abri-las."))
        self.hint.setObjectName("homeHint")
        column.addSpacing(SPACE.x4 + 2)
        column.addWidget(self.hint)
        column.addStretch(1)
        outer.addWidget(self.content)
        return page

    # ---- recentes ----

    def set_recent(self, paths):
        """Últimos arquivos abertos ou salvos, com pasta, data e tamanho do disco.

        As dimensões não entram: ler o cabeçalho de uma imagem é trabalho do motor,
        não da interface.
        """
        self.recent_paths = [str(path) for path in list(paths)[:RECENT_SHOWN]]
        self._fill()

    def _fill(self):
        self.recent.clear()
        needle = self.filter.text().strip().lower()
        shown = 0
        for path in self.recent_paths:
            location = Path(path)
            if needle and needle not in location.name.lower() and needle not in str(location.parent).lower():
                continue
            try:
                info = location.stat()
                when, size = human_time(info.st_mtime), human_size(info.st_size)
            except OSError:  # arquivo movido ou em unidade desconectada
                when, size = "—", "—"
            item = QTreeWidgetItem([location.name, str(location.parent), when, size])
            item.setIcon(0, icon("image", self.light, True))
            item.setData(0, Qt.ItemDataRole.UserRole, str(location))
            item.setToolTip(0, str(location))
            for index, (_, _, align) in enumerate(RECENT_COLUMNS):
                item.setTextAlignment(index, align | Qt.AlignmentFlag.AlignVCenter)
            self.recent.addTopLevelItem(item)
            shown += 1
        if not shown:  # sem linhas a tabela vira uma faixa com a explicação
            empty = QTreeWidgetItem([
                tr("Nenhum recente com esse nome.") if self.recent_paths
                else tr("Nenhum arquivo recente ainda."), "", "", "",
            ])
            empty.setFlags(Qt.ItemFlag.NoItemFlags)
            self.recent.addTopLevelItem(empty)
        # a tabela abraça o conteúdo: cabeçalho de 32 px e linhas de 40 px
        rows = max(shown, 1)
        self.recent.setFixedHeight(METRICS.recent_head + rows * METRICS.recent_row)
        self.hint.setVisible(bool(shown))
        self._resize_columns()

    def _apply_filter(self, _text=None):
        self._fill()

    def _open_recent(self, item, _column=0):
        path = item.data(0, Qt.ItemDataRole.UserRole)
        if path:
            self.recentRequested.emit(path)

    def _resize_columns(self):
        width = max(320, self.recent.viewport().width())
        used = 0
        for index, (_, share, _) in enumerate(RECENT_COLUMNS):
            size = width * share // 100 if index < len(RECENT_COLUMNS) - 1 else width - used
            self.recent.setColumnWidth(index, size)
            used += size

    # ---- estado ----

    def set_light(self, light):
        self.light = light
        for item in getattr(self, "nav_items", []):
            item.set_light(light)
        self._fill()

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self._resize_columns()


class DocumentWorkspace(QWidget):
    documentActivated = Signal(int)
    documentCloseRequested = Signal(int)
    commandRequested = Signal(int)
    presetRequested = Signal(int, int)
    changed = Signal()

    def __init__(self, engine, *, light=False, parent=None):
        super().__init__(parent)
        row = QHBoxLayout(self)
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(0)
        self.tool_palette = ToolPalette(light=light)
        row.addWidget(self.tool_palette)
        body = QWidget()
        layout = QVBoxLayout(body)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        self.tabs = QTabBar()
        self.tabs.setObjectName("documents")
        self.tabs.setExpanding(False)
        self.tabs.setMovable(False)
        self.tabs.setTabsClosable(True)
        self.tabs.setUsesScrollButtons(True)
        self.tabs.setDrawBase(False)
        self.tabs.setElideMode(Qt.TextElideMode.ElideMiddle)
        self.tabs.setFixedHeight(METRICS.document_tabs)  # fila de 36 px do design
        self.tabs.currentChanged.connect(self.documentActivated.emit)
        self.tabs.tabCloseRequested.connect(self.documentCloseRequested.emit)
        layout.addWidget(self.tabs)
        self.stack = QStackedWidget()
        self.canvas = make_canvas(engine)
        self.canvas.changed.connect(self.changed.emit)
        self.welcome = WelcomePage(light=light)
        self.welcome.commandRequested.connect(self.commandRequested.emit)
        self.welcome.presetRequested.connect(self.presetRequested.emit)
        self.stack.addWidget(self.welcome)
        self.stack.addWidget(self.canvas)
        layout.addWidget(self.stack, 1)
        row.addWidget(body, 1)

    def set_light(self, light):
        self.tool_palette.set_light(light)
        self.welcome.set_light(light)

    def sync(self, state):
        document, sessions = state.get("doc"), state["sessions"]
        self.tabs.setVisible(bool(sessions))
        # A tela inicial do design não tem caixa de ferramentas: ela volta com o documento.
        self.tool_palette.setVisible(bool(document))
        self.stack.setCurrentIndex(1 if document else 0)
        with QSignalBlocker(self.tabs):
            while self.tabs.count() > len(sessions):
                self.tabs.removeTab(self.tabs.count() - 1)
            while self.tabs.count() < len(sessions):
                self.tabs.addTab("")
            for index, session in enumerate(sessions):
                shown = tr_name(session["name"])
                label = shown + (" ●" if session["dirty"] else "")
                tooltip = shown
                if document and index == state["active"]:
                    label += f'   {document["zoom"] * 100:.0f}%'
                    tooltip += f' @ {document["zoom"] * 100:.1f}% (RGB/8)'
                self.tabs.setTabText(index, label)
                self.tabs.setTabToolTip(index, tooltip)
            self.tabs.setCurrentIndex(state["active"])
        self.tool_palette.sync(state)
        self.canvas.sync(state)
