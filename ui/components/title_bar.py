"""Barra de título integrada: marca, menus, busca de comandos e botões da janela.

No Windows e no Linux a janela não usa a moldura do sistema; esta barra ocupa o
lugar dela, como em editores de imagem e no VS Code. Arrastar o espaço livre
move a janela, clique duplo maximiza, e as bordas continuam redimensionando
(FramelessResizer). Mover e redimensionar usam as operações nativas do sistema
(QWindow.startSystemMove/startSystemResize), então encaixe e animações seguem o SO.
"""

import ctypes as C
import sys

from PySide6.QtCore import QEvent, QObject, QPointF, QRectF, QSize, Qt, Signal
from PySide6.QtGui import QColor, QCursor, QFontMetrics, QPainter, QPen
from PySide6.QtWidgets import QAbstractButton, QApplication, QHBoxLayout, QLabel, QPushButton, QSizePolicy, QWidget

from ui.translations import tr
from ui.components.common import tool_button
from ui import brand
from ui.style import icon
from ui.themes import METRICS, SPACE, tokens

# Medidas do design (ui/themes.py): faixa de 40 px, busca de 420 × 26 no centro,
# botões da janela de 46 × 40 sem raio.
BAR_HEIGHT = METRICS.title_bar
SEARCH_WIDTH = METRICS.search_width
SEARCH_HINT = "Buscar comandos, ferramentas e arquivos"
CAPTION_WIDTH = METRICS.caption_button
EDGE = 6  # largura, em px lógicos, da faixa de redimensionar nas bordas
# Vermelho de fechar: convenção do Windows, igual nos dois temas (o glifo fica branco).
CLOSE_HOVER = "#e81123"
CLOSE_PRESS = "#c42b1c"
GLYPH_STROKE = 1.25  # px lógicos: 1,0 cosmético saía fino demais acima de 100%
GLYPH_HALF = 5.0     # meio lado do desenho


class CaptionButton(QAbstractButton):
    """Minimizar, maximizar/restaurar ou fechar, desenhado com linhas finas (nítido em qualquer escala)."""

    def __init__(self, kind, tooltip, parent=None):
        super().__init__(parent)
        self.kind = kind
        self.light = False
        self.maximized = False
        self.setToolTip(tooltip)
        self.setFixedSize(CAPTION_WIDTH, BAR_HEIGHT)
        self.setFocusPolicy(Qt.FocusPolicy.NoFocus)
        self.setAttribute(Qt.WidgetAttribute.WA_Hover)

    def sizeHint(self):
        return QSize(CAPTION_WIDTH, BAR_HEIGHT)

    def paintEvent(self, event):
        t = tokens(self.light)
        p = QPainter(self)
        hovered, pressed = self.underMouse(), self.isDown()
        glyph = QColor(t.text)
        if self.kind == "close" and (hovered or pressed):
            p.fillRect(self.rect(), QColor(CLOSE_PRESS if pressed else CLOSE_HOVER))
            glyph = QColor("#ffffff")
        elif hovered or pressed:
            p.fillRect(self.rect(), QColor(t.selected if pressed else t.hover))
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        pen = QPen(glyph, GLYPH_STROKE)
        pen.setCapStyle(Qt.PenCapStyle.RoundCap)
        pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
        p.setPen(pen)
        c = QPointF(self.width() / 2, self.height() / 2)
        s = GLYPH_HALF
        if self.kind == "minimize":
            p.drawLine(QPointF(c.x() - s, c.y()), QPointF(c.x() + s, c.y()))
        elif self.kind == "maximize" and not self.maximized:
            p.drawRect(QRectF(c.x() - s, c.y() - s, 2 * s, 2 * s))
        elif self.kind == "maximize":  # restaurar: dois quadrados sobrepostos
            p.drawRect(QRectF(c.x() - s, c.y() - s + 2, 2 * s - 2, 2 * s - 2))
            p.drawLine(QPointF(c.x() - s + 2, c.y() - s), QPointF(c.x() + s, c.y() - s))
            p.drawLine(QPointF(c.x() + s, c.y() - s), QPointF(c.x() + s, c.y() + s - 2))
        else:
            p.drawLine(QPointF(c.x() - s, c.y() - s), QPointF(c.x() + s, c.y() + s))
            p.drawLine(QPointF(c.x() - s, c.y() + s), QPointF(c.x() + s, c.y() - s))


class TitleBar(QWidget):
    """Uma única faixa no topo: substitui a barra de título do sistema e a barra de menus."""

    themeToggleRequested = Signal()
    panelsToggleRequested = Signal()
    commandPaletteRequested = Signal()

    def __init__(self, menu_bar, *, light=False, parent=None):
        super().__init__(parent)
        self.setObjectName("titleBar")
        self.setAttribute(Qt.WidgetAttribute.WA_StyledBackground)
        self.setFixedHeight(BAR_HEIGHT)
        self.light = light
        row = QHBoxLayout(self)
        row.setContentsMargins(SPACE.x3 - 2, 0, 0, 0)
        row.setSpacing(SPACE.x1 // 2)

        self.logo = QLabel()
        self.logo.setFixedSize(METRICS.brand, METRICS.brand)
        self._paint_logo()
        self.logo.setToolTip(brand.APP_NAME)
        self.logo.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
        row.addWidget(self.logo)
        row.addSpacing(SPACE.x2)  # folga entre a marca e os menus

        self.menu_bar = menu_bar
        menu_bar.setNativeMenuBar(False)
        menu_bar.setSizePolicy(QSizePolicy.Policy.Maximum, QSizePolicy.Policy.Preferred)
        row.addWidget(menu_bar, 0, Qt.AlignmentFlag.AlignVCenter)
        row.addStretch(1)  # espaço livre: arrastar move a janela

        # busca de comandos com o nome do documento, centralizada na janela (posicionada em resizeEvent)
        self.title = QPushButton(self)
        self.title.setObjectName("commandSearch")
        self.title.setIconSize(QSize(METRICS.icon_small, METRICS.icon_small))
        self.title.setFocusPolicy(Qt.FocusPolicy.NoFocus)
        self.title.setCursor(Qt.CursorShape.PointingHandCursor)
        self.title.setToolTip(tr("Paleta de comandos (Ctrl+Shift+P)"))
        self.title.setAccessibleName(tr("Pesquisar comandos"))
        self.title.clicked.connect(self.commandPaletteRequested.emit)
        self._full_title = ""

        self.theme_button = tool_button("sun", tr("Alternar tema claro/escuro"), self.themeToggleRequested.emit, light=light)
        self.panels_button = tool_button("panel-right", tr("Mostrar/ocultar painéis"), self.panelsToggleRequested.emit, light=light)
        for button in (self.theme_button, self.panels_button):
            button.setFocusPolicy(Qt.FocusPolicy.NoFocus)
            button.setFixedSize(METRICS.icon_button, METRICS.icon_button)
            row.addWidget(button)
        row.addSpacing(SPACE.x2)  # folga antes dos botões da janela

        self.minimize_button = CaptionButton("minimize", "Minimizar")
        self.maximize_button = CaptionButton("maximize", "Maximizar")
        self.close_button = CaptionButton("close", tr("Fechar"))
        self.minimize_button.clicked.connect(lambda: self.window().showMinimized())
        self.maximize_button.clicked.connect(self.toggle_maximized)
        self.close_button.clicked.connect(lambda: self.window().close())
        for button in (self.minimize_button, self.maximize_button, self.close_button):
            row.addWidget(button)
        self.set_light(light)

    # ---- estado ----

    def _paint_logo(self):
        """Marca desenhada na densidade da tela atual (nítida em 125%, 150%, 200%)."""
        self.logo.setPixmap(brand.render(METRICS.brand, self.devicePixelRatioF()))

    def event(self, event):
        if event.type() == QEvent.Type.DevicePixelRatioChange:  # a janela mudou de monitor ou de escala
            self._paint_logo()
        return super().event(event)

    def showEvent(self, event):
        super().showEvent(event)
        self._paint_logo()

    def set_light(self, light):
        self.light = light
        for button in (self.minimize_button, self.maximize_button, self.close_button):
            button.light = light
            button.update()
        self.title.setIcon(icon("search", light))
        self._place_title()  # a folha nova muda a largura dos menus

    def set_title(self, text):
        self._full_title = text
        self._place_title()

    def sync_window_state(self):
        maximized = self.window().isMaximized()
        self.maximize_button.maximized = maximized
        self.maximize_button.setToolTip("Restaurar" if maximized else "Maximizar")
        self.maximize_button.update()

    def toggle_maximized(self):
        window = self.window()
        window.showNormal() if window.isMaximized() else window.showMaximized()

    # ---- título centralizado sem cobrir menus nem botões ----

    def _place_title(self):
        if self.layout() is not None:
            self.layout().activate()  # geometria recém-mudada (tema, fonte) antes de medir
        left = self.menu_bar.geometry().right() + SPACE.x3
        right = self.theme_button.geometry().left() - SPACE.x3
        if right - left < METRICS.search_width // 3:  # janela estreita: só o título cabe
            self.title.hide()
            return
        width = min(SEARCH_WIDTH, right - left)
        x = max(left, min((self.width() - width) // 2, right - width))
        metrics = QFontMetrics(self.title.font())
        # O cabeçalho do design mostra sempre a busca: o nome do documento fica na aba.
        text = tr(SEARCH_HINT)
        self.title.setToolTip(
            f"{self._full_title} · Paleta de comandos (Ctrl+Shift+P)" if self._full_title
            else tr("Paleta de comandos (Ctrl+Shift+P)")
        )
        room = width - METRICS.icon_small - 2 * SPACE.x3  # ícone e recuos do botão
        self.title.setText(metrics.elidedText(text, Qt.TextElideMode.ElideMiddle, room))
        self.title.setGeometry(x, (self.height() - METRICS.search) // 2, width, METRICS.search)
        self.title.show()

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self._place_title()

    # ---- mover e maximizar ----

    def mousePressEvent(self, event):
        handle = self.window().windowHandle()
        if event.button() == Qt.MouseButton.LeftButton and handle is not None:
            handle.startSystemMove()
            event.accept()
            return
        super().mousePressEvent(event)

    def mouseDoubleClickEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton:
            self.toggle_maximized()
            event.accept()


class FramelessResizer(QObject):
    """Faixas invisíveis nas bordas de uma janela sem moldura para redimensioná-la.

    Observa o mouse em toda a aplicação: perto da borda mostra o cursor de
    redimensionar e, ao pressionar, entrega a operação ao sistema.
    """

    CURSORS = {
        Qt.Edge.LeftEdge: Qt.CursorShape.SizeHorCursor,
        Qt.Edge.RightEdge: Qt.CursorShape.SizeHorCursor,
        Qt.Edge.TopEdge: Qt.CursorShape.SizeVerCursor,
        Qt.Edge.BottomEdge: Qt.CursorShape.SizeVerCursor,
    }

    def __init__(self, window):
        super().__init__(window)
        self.window = window
        self.edges = Qt.Edge(0)
        QApplication.instance().installEventFilter(self)

    def _edges_at(self, global_pos):
        w = self.window
        if w.isMaximized() or w.isFullScreen() or not w.isVisible():
            return Qt.Edge(0)
        local = w.mapFromGlobal(global_pos)
        if not w.rect().contains(local):
            return Qt.Edge(0)
        edges = Qt.Edge(0)
        if local.x() < EDGE:
            edges |= Qt.Edge.LeftEdge
        elif local.x() >= w.width() - EDGE:
            edges |= Qt.Edge.RightEdge
        if local.y() < EDGE:
            edges |= Qt.Edge.TopEdge
        elif local.y() >= w.height() - EDGE:
            edges |= Qt.Edge.BottomEdge
        return edges

    def _cursor_for(self, edges):
        corner_a = Qt.Edge.LeftEdge | Qt.Edge.TopEdge
        corner_b = Qt.Edge.RightEdge | Qt.Edge.BottomEdge
        if edges in (corner_a, corner_b):
            return Qt.CursorShape.SizeFDiagCursor
        if edges & (Qt.Edge.LeftEdge | Qt.Edge.RightEdge) and edges & (Qt.Edge.TopEdge | Qt.Edge.BottomEdge):
            return Qt.CursorShape.SizeBDiagCursor
        for edge, cursor in self.CURSORS.items():
            if edges & edge:
                return cursor
        return None

    def _set_edges(self, edges):
        if edges == self.edges:
            return
        if self.edges:
            QApplication.restoreOverrideCursor()
        self.edges = edges
        if edges:
            QApplication.setOverrideCursor(QCursor(self._cursor_for(edges)))

    def eventFilter(self, watched, event):
        kind = event.type()
        if kind not in (QEvent.Type.MouseMove, QEvent.Type.MouseButtonPress, QEvent.Type.HoverMove):
            return False
        if not isinstance(watched, QWidget) or watched.window() is not self.window:
            return False
        if QApplication.mouseButtons() != Qt.MouseButton.NoButton and kind != QEvent.Type.MouseButtonPress:
            return False
        edges = self._edges_at(QCursor.pos())
        self._set_edges(edges)
        if kind == QEvent.Type.MouseButtonPress and edges and event.button() == Qt.MouseButton.LeftButton:
            handle = self.window.windowHandle()
            if handle is not None and handle.startSystemResize(edges):
                self._set_edges(Qt.Edge(0))
                return True
        return False


def _add_taskbar_styles(hwnd):
    """Sem moldura, o Windows não minimiza nem restaura a janela pelo botão da barra de tarefas.

    Os estilos de minimizar/maximizar devolvem esse comportamento; nenhum botão do
    sistema aparece, porque a janela continua sem barra de título.
    """
    user32 = C.windll.user32
    get_style = getattr(user32, "GetWindowLongPtrW", user32.GetWindowLongW)
    set_style = getattr(user32, "SetWindowLongPtrW", user32.SetWindowLongW)
    get_style.restype = C.c_ssize_t
    get_style.argtypes = [C.c_void_p, C.c_int]
    set_style.restype = C.c_ssize_t
    set_style.argtypes = [C.c_void_p, C.c_int, C.c_ssize_t]
    gwl_style, ws_minimizebox, ws_maximizebox = -16, 0x00020000, 0x00010000
    set_style(hwnd, gwl_style, get_style(hwnd, gwl_style) | ws_minimizebox | ws_maximizebox)


def polish_native_frame(window, border_color):
    """Acabamento nativo de uma janela sem moldura (só no Windows).

    Devolve True quando o próprio sistema desenha cantos arredondados e a borda de
    1 px (Windows 11); com False a janela desenha a borda dela.
    """
    if sys.platform != "win32" or QApplication.platformName() != "windows":
        return False
    try:
        hwnd = C.c_void_p(int(window.winId()))
        _add_taskbar_styles(hwnd)
        dwm = C.windll.dwmapi
        corner = C.c_int(2)  # DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_ROUND
        if dwm.DwmSetWindowAttribute(hwnd, 33, C.byref(corner), C.sizeof(corner)) != 0:
            return False  # Windows 10 não tem esse atributo
        color = QColor(border_color)
        colorref = C.c_uint(color.red() | color.green() << 8 | color.blue() << 16)
        dwm.DwmSetWindowAttribute(hwnd, 34, C.byref(colorref), C.sizeof(colorref))  # DWMWA_BORDER_COLOR
        return True
    except (AttributeError, OSError):
        return False

# ---------------------------------------------------------------------------
# Diálogos e janelas com moldura do sistema
# ---------------------------------------------------------------------------

# Atributos do DWM (dwmapi.h). 19 é o número antigo do modo escuro (Windows 10 até 1909).
_DWMWA_DARK_MODE_OLD, _DWMWA_DARK_MODE = 19, 20
_DWMWA_BORDER_COLOR, _DWMWA_CAPTION_COLOR, _DWMWA_TEXT_COLOR = 34, 35, 36


def has_native_caption(widget):
    """Janela de topo com barra de título do sistema: diálogos, janelas e painéis flutuantes.

    Menus, dicas e a janela principal (sem moldura) ficam de fora.
    """
    if not widget.isWindow() or widget.windowFlags() & Qt.WindowType.FramelessWindowHint:
        return False
    return widget.windowType() in (Qt.WindowType.Window, Qt.WindowType.Dialog, Qt.WindowType.Tool)


def _colorref(value):
    color = QColor(value)
    return C.c_uint(color.red() | color.green() << 8 | color.blue() << 16)


def theme_native_caption(window, light):
    """Pinta a barra de título do sistema nas cores do tema (só no Windows).

    Windows 11 recebe a cor exata da barra da janela principal, a cor do texto e a
    borda; o Windows 10 só tem o modo escuro do sistema. Devolve False fora do Windows.
    """
    if sys.platform != "win32" or QApplication.platformName() != "windows":
        return False
    try:
        hwnd = C.c_void_p(int(window.winId()))
        dwm = C.windll.dwmapi
        dark = C.c_int(0 if light else 1)
        if dwm.DwmSetWindowAttribute(hwnd, _DWMWA_DARK_MODE, C.byref(dark), C.sizeof(dark)) != 0:
            dwm.DwmSetWindowAttribute(hwnd, _DWMWA_DARK_MODE_OLD, C.byref(dark), C.sizeof(dark))
        t = tokens(light)
        for attribute, value in ((_DWMWA_CAPTION_COLOR, t.shell), (_DWMWA_TEXT_COLOR, t.text),
                                 (_DWMWA_BORDER_COLOR, t.control_border)):
            ref = _colorref(value)
            dwm.DwmSetWindowAttribute(hwnd, attribute, C.byref(ref), C.sizeof(ref))  # sem efeito no Windows 10
        return True
    except (AttributeError, OSError):
        return False


class NativeCaptionTheme(QObject):
    """Filtro de eventos da aplicação: cada diálogo ou janela com moldura do sistema que
    aparece recebe a barra de título do tema atual antes de ser desenhada na tela
    (o evento Show chega depois de a janela nativa existir e antes de ela ser exibida).

    Vale também para diálogos prontos do Qt (QMessageBox, QInputDialog, QColorDialog).
    As caixas de arquivo nativas do Windows não são widgets do Qt e seguem o tema do sistema.
    """

    def __init__(self, is_light, parent=None):
        super().__init__(parent)
        self.is_light = is_light

    def eventFilter(self, watched, event):
        if event.type() == QEvent.Type.Show and isinstance(watched, QWidget) and has_native_caption(watched):
            theme_native_caption(watched, self.is_light())
        return False

    def retheme(self):
        """Depois de trocar o tema: reaplica nas janelas com moldura que estão abertas."""
        for widget in QApplication.topLevelWidgets():
            if widget.isVisible() and has_native_caption(widget):
                theme_native_caption(widget, self.is_light())
