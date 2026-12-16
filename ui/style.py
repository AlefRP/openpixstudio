from functools import lru_cache
from PySide6.QtCore import Qt, QByteArray
from PySide6.QtGui import QBrush, QColor, QFont, QIcon, QPainter, QPalette, QPixmap
from PySide6.QtSvg import QSvgRenderer
from PySide6.QtWidgets import QProxyStyle, QStyle, QStyleFactory
from ui.paths import ROOT
from ui.themes import FONT, METRICS, RADIUS, SPACE, tokens

# 28 é o MESSAGE_ICON_SIZE: os ícones de QMessageBox são desenhados nativamente
# nesse tamanho (reescalar o pixmap de 32 perde a opacidade do traço).
ICON_SIZES = (16, 20, 24, 28, 32, 48, 64)


def _pixmaps(name, color):
    path = ROOT / "assets/icons" / f"{name}.svg"
    if not path.exists():
        path = ROOT / "assets/icons/image.svg"
    renderer = QSvgRenderer(QByteArray(path.read_text().replace("currentColor", color).encode()))
    for size in ICON_SIZES:
        pix = QPixmap(size, size)
        pix.fill(Qt.GlobalColor.transparent)
        p = QPainter(pix)
        renderer.render(p)
        p.end()
        yield pix


def tinted_pixmap(name, color, size, ratio=1.0):
    """Ícone numa cor qualquer do tema (ex.: links da tela inicial), em `size` px lógicos.

    `ratio` é o devicePixelRatio da tela: o ícone é desenhado no tamanho físico, nítido em 150%.
    """
    ratio = ratio if ratio and ratio > 0 else 1.0
    pixels = max(1, round(size * ratio))
    path = ROOT / "assets/icons" / f"{name}.svg"
    if not path.exists():
        path = ROOT / "assets/icons/image.svg"
    renderer = QSvgRenderer(QByteArray(path.read_text().replace("currentColor", color).encode()))
    pix = QPixmap(pixels, pixels)
    pix.fill(Qt.GlobalColor.transparent)
    p = QPainter(pix)
    renderer.render(p)
    p.end()
    pix.setDevicePixelRatio(pixels / size)
    return pix


@lru_cache(maxsize=200)
def icon(name, light=False, quiet=False):
    """Ícone Lucide na cor do tema.

    quiet=True é o ícone das barras de ferramentas do design: apagado (muted) em
    repouso, cor do texto com o mouse por cima e no destaque quando ativo — a
    ferramenta e a aba ativas são os dois lugares em que o violeta da marca
    assinala estado (botão marcado, sobre o fundo accent-soft).
    """
    t = tokens(light)
    out = QIcon()
    if not quiet:
        for pix in _pixmaps(name, t.text):
            out.addPixmap(pix)
        return out
    for color, mode, state in (
        (t.muted, QIcon.Mode.Normal, QIcon.State.Off),
        (t.text, QIcon.Mode.Active, QIcon.State.Off),
        (t.accent, QIcon.Mode.Normal, QIcon.State.On),
        (t.accent, QIcon.Mode.Active, QIcon.State.On),
    ):
        for pix in _pixmaps(name, color):
            out.addPixmap(pix, mode, state)
    return out


def qss_color(value):
    """Cor do token em rgba(): as folhas de estilo do Qt não leem #AARRGGBB com segurança."""
    c = QColor(value)
    return f"rgba({c.red()}, {c.green()}, {c.blue()}, {c.alpha()})"


# Ícones das caixas de mensagem (QMessageBox): Lucide nas cores do tema, no lugar
# dos ícones do sistema (o "?" azul do Windows não pertence à identidade do OpenPix Studio).
MESSAGE_ICONS = {
    QStyle.StandardPixmap.SP_MessageBoxQuestion: ("circle-help", "strong"),
    QStyle.StandardPixmap.SP_MessageBoxInformation: ("info", "strong"),
    QStyle.StandardPixmap.SP_MessageBoxWarning: ("triangle-alert", "accent"),
    QStyle.StandardPixmap.SP_MessageBoxCritical: ("circle-x", "accent"),
}
MESSAGE_ICON_SIZE = 28


def message_icon(kind, light=False):
    name, role = MESSAGE_ICONS[kind]
    return _colored_icon(name, getattr(tokens(light), role))  # a cor entra na chave: segue o destaque escolhido


@lru_cache(maxsize=32)
def _colored_icon(name, color):
    out = QIcon()
    for pix in _pixmaps(name, color):
        out.addPixmap(pix)
    return out


class OpenPixStudioStyle(QProxyStyle):
    """Fusion com os ícones de mensagem do tema; o resto do desenho fica com a folha de estilos."""

    def __init__(self, light=False):
        super().__init__(QStyleFactory.create("Fusion"))
        self.light = light

    def standardIcon(self, pixmap, option=None, widget=None):
        if pixmap in MESSAGE_ICONS:
            return message_icon(pixmap, self.light)
        return super().standardIcon(pixmap, option, widget)

    def pixelMetric(self, metric, option=None, widget=None):
        if metric == QStyle.PixelMetric.PM_MessageBoxIconSize:
            return MESSAGE_ICON_SIZE
        return super().pixelMetric(metric, option, widget)


_installed = {}  # aplicação -> estilo: referência viva para o Python não coletar o estilo


def install_style(app, light=False):
    """Instala o estilo do OpenPix Studio uma vez e atualiza o tema dos ícones de mensagem.

    Com folha de estilos ativa, app.style() devolve o invólucro interno do Qt (não o
    nosso estilo), então a instalação é lembrada aqui e na propriedade da aplicação.
    """
    style = _installed.get(id(app))
    if style is None or app.property("openpixstudioStyle") != id(style):
        style = OpenPixStudioStyle(light)
        app.setStyle(style)
        app.setProperty("openpixstudioStyle", id(style))
        _installed[id(app)] = style
    style.light = light




@lru_cache(maxsize=8)
def checker_tile(light, size=METRICS.checker):
    """Xadrez de transparência do design: dois tons do próprio tema, quadrados de 12 px.

    Único lugar que desenha o xadrez; tela, navegador, canais, degradês, miniaturas e
    Dissolver usam este ladrilho para o claro e o escuro combinarem.
    """
    tile = QPixmap(size * 2, size * 2)
    t = tokens(light)
    tile.fill(QColor(t.check_a))
    painter = QPainter(tile)
    painter.fillRect(0, 0, size, size, QColor(t.check_b))
    painter.fillRect(size, size, size, size, QColor(t.check_b))
    painter.end()
    return tile


def checker_brush(light, size=METRICS.checker):
    """Pincel do xadrez de transparência, para preencher uma área."""
    return QBrush(checker_tile(light, size))


def tracked_font(widget, percent):
    """Espaçamento entre letras, em % da largura do caractere.

    As folhas de estilo do Qt não têm letter-spacing; o design pede +6% nos
    rótulos de seção em caixa alta e −2% no nome do programa.
    """
    font = widget.font()
    font.setLetterSpacing(QFont.SpacingType.PercentageSpacing, 100 + percent)
    widget.setFont(font)


def theme(app, light=False):
    install_style(app, light)
    t = tokens(light)
    m, s, r, f = METRICS, SPACE, RADIUS, FONT
    # Cores com transparência (hover, selected, accent-soft) só entram na folha
    # de estilos por qss_color: o Qt não lê #AARRGGBB com segurança.
    bg, panel, raised, surface = t.shell, t.panel, t.raised, t.surface
    field, text, dim, strong = t.field, t.text, t.muted, t.strong
    border, control = t.border, t.control_border
    hover, selected = qss_color(t.hover), qss_color(t.selected)
    accent, accent_soft = t.accent, qss_color(t.accent_soft)
    accent_line = qss_color(t.accent_line)

    # Alturas: no Qt, min-height vale para o conteúdo, então a borda e o recuo
    # vertical entram por fora. Os nomes dizem a medida do design que está sendo
    # reproduzida.
    button_box = m.button - 2 * m.hairline          # botão de 30 px com borda de 1
    field_box = m.field - 2 * m.hairline            # campo de 28 px com borda de 1
    icon_pad = (m.icon_button - m.icon) // 2        # ícone de 16 centrado em 28
    small_pad = (m.small_button - m.icon_small) // 2
    tab_top = m.panel_tabs - m.tab - m.hairline     # aba de 30 px na fila de 36
    tab_box = m.tab - m.accent_bar                  # conteúdo acima do sublinhado
    doc_tab_box = m.document_tabs - m.hairline - m.accent_bar
    menu_pad = (m.menu_item - (f.menu + 5)) // 2    # item de menu de 26 px
    segment_box = m.segment - 2 * m.hairline

    pal = QPalette()
    for role, col in [
        (QPalette.ColorRole.Window, panel),
        (QPalette.ColorRole.WindowText, text),
        (QPalette.ColorRole.Base, field),
        (QPalette.ColorRole.AlternateBase, panel),
        (QPalette.ColorRole.Text, text),
        (QPalette.ColorRole.Button, panel),
        (QPalette.ColorRole.ButtonText, text),
        (QPalette.ColorRole.Highlight, t.selected),
        (QPalette.ColorRole.HighlightedText, t.strong),
        (QPalette.ColorRole.ToolTipBase, raised),
        (QPalette.ColorRole.ToolTipText, text),
        (QPalette.ColorRole.Link, t.link),
        (QPalette.ColorRole.PlaceholderText, dim),
    ]:
        pal.setColor(role, QColor(col))
    if hasattr(QPalette.ColorRole, "Accent"):  # Qt 6.6+: caixas de seleção e controles do estilo
        pal.setColor(QPalette.ColorRole.Accent, QColor(accent))
    pal.setColor(QPalette.ColorGroup.Disabled, QPalette.ColorRole.Text, QColor(dim))
    pal.setColor(QPalette.ColorGroup.Disabled, QPalette.ColorRole.ButtonText, QColor(dim))
    app.setPalette(pal)
    app.setStyleSheet(f"""
QWidget {{ font-family: "Segoe UI"; font-size: {f.body}px; color: {text}; }}
QMainWindow {{ background: {bg}; }}
QDialog {{ background: {raised}; }}
QWidget#welcome {{ background: {t.editor}; }}
QToolTip {{ background: {raised}; color: {text}; border: {m.hairline}px solid {control}; border-radius: {r.sm}px; padding: {s.x1}px {s.x2 - 2}px; }}

/* barra de opções da ferramenta ({m.options_bar} px) */
QToolBar {{ background: {bg}; border: 0; border-bottom: {m.hairline}px solid {border}; spacing: {s.x2}px; padding: 0 {s.x3}px 0 {s.x2}px; }}
QToolBar::separator {{ background: {border}; width: {m.hairline}px; margin: {s.x3 - 2}px {s.x1 // 2}px; }}
QToolBar#options {{ min-height: {m.options_bar - m.hairline}px; }}
QToolBar#options QLabel#optionLabel, QToolBar#options QLabel#optionCaption, QFrame#optionsPanel QLabel#optionLabel {{ color: {dim}; font-size: {f.label}px; }}
QToolBar#options QLabel#optionLabel:hover, QFrame#optionsPanel QLabel#optionLabel:hover {{ color: {text}; }}
QToolBar#options QSpinBox#optionField, QToolBar#options QComboBox#optionField, QFrame#optionsPanel QSpinBox#optionField {{ min-height: {field_box}px; padding: 0 {s.x2}px; border: {m.hairline}px solid {border}; border-radius: {r.sm}px; background: {field}; }}
QToolBar#options QSpinBox#optionField:hover, QToolBar#options QComboBox#optionField:hover, QFrame#optionsPanel QSpinBox#optionField:hover {{ border-color: {control}; }}
QToolBar#options QSpinBox#optionField:focus, QFrame#optionsPanel QSpinBox#optionField:focus {{ border-color: {accent}; }}
QToolButton#toolChip {{ color: {strong}; font-weight: 600; font-size: {f.title}px; border-radius: {r.chip}px; min-height: {m.button}px; padding: 0 {s.x6}px 0 {s.x2}px; }}
QToolButton#toolChip::menu-indicator {{ image: none; width: 0; }}
QToolButton#optionPopup {{ border: {m.hairline}px solid {border}; border-radius: {r.sm}px; background: {field}; min-height: {field_box}px; padding: 0 {s.x6}px 0 {s.x2}px; }}
QToolButton#optionPopup:hover {{ border-color: {control}; }}
QFrame#optionsPanel {{ background: {raised}; border: {m.hairline}px solid {control}; border-radius: {r.md}px; }}
QFrame#optionsPanel QSpinBox#optionField:disabled {{ color: {dim}; }}
QToolButton#primaryTool {{ background: {t.primary}; color: {t.on_accent}; border: 0; border-radius: {r.sm}px; font-weight: 600; min-height: {m.field}px; padding: 0 {s.x3}px; }}
QToolButton#primaryTool:hover {{ background: {t.primary_hover}; }}
QToolButton#primaryTool:disabled {{ background: {surface}; color: {dim}; }}

QListWidget#adjustmentList {{ padding: {s.x1 // 2}px {s.x1}px; }}
QListWidget#adjustmentList::item {{ border: 0; border-radius: {r.sm}px; padding: {s.x1 // 2}px {s.x2 - 2}px; }}
QListWidget#adjustmentList::item:disabled {{ color: {dim}; background: transparent; }}

/* botão só de ícone: {m.icon_button} px com ícone de {m.icon} px */
QToolButton {{ border: 0; border-radius: {r.sm}px; padding: {icon_pad}px; background: transparent; }}
QToolButton:hover {{ background: {hover}; }}
QToolButton:pressed {{ background: {selected}; }}
QToolButton:checked, QToolButton:checked:hover {{ background: {selected}; }}

/* caixa de ferramentas: a ativa recebe fundo no destaque suave e ícone no destaque */
QFrame#toolbox {{ background: {bg}; border-right: {m.hairline}px solid {border}; }}
QToolButton#tool {{ border: 0; border-radius: {r.chip}px; padding: 0; background: transparent; }}
QToolButton#tool:hover {{ background: {hover}; }}
QToolButton#tool:checked, QToolButton#tool:checked:hover {{ background: {accent_soft}; }}
QToolButton#tool::menu-indicator {{ image: none; width: 0; }}
QPushButton#swapColors {{ background: transparent; border: 0; padding: 0; border-radius: {r.sm}px; }}
QPushButton#swapColors:hover {{ background: {hover}; }}

/* barra de título ({m.title_bar} px) com a busca de comandos no centro */
QWidget#titleBar {{ background: {bg}; border-bottom: {m.hairline}px solid {border}; }}
QLabel#windowTitle {{ color: {dim}; }}
QPushButton#commandSearch {{ background: {field}; color: {dim}; border: {m.hairline}px solid {control}; border-radius: {r.chip}px; padding: 0 {s.x2}px 0 {s.x3 - 2}px; min-height: {m.search - 2 * m.hairline}px; max-height: {m.search - 2 * m.hairline}px; font-size: {f.body}px; text-align: left; }}
QPushButton#commandSearch:hover {{ color: {text}; border-color: {control}; background: {field}; }}
QMenuBar {{ background: transparent; padding: 0; font-size: {f.menu}px; }}
QMenuBar::item {{ padding: {menu_pad}px {s.x2}px; margin: 0; border-radius: {r.control}px; }}
QMenuBar::item:selected {{ background: {hover}; }}
QMenu {{ background: {raised}; border: {m.hairline}px solid {control}; border-radius: {r.md}px; padding: {s.x1}px; }}
QMenu::item {{ padding: {s.x1 + 1}px {s.x6 + 2}px {s.x1 + 1}px {s.x3 - 2}px; border-radius: {r.control}px; }}
QMenu::item:selected {{ background: {selected}; color: {strong}; }}
QMenu::item:disabled {{ color: {dim}; }}
QMenu::separator {{ height: {m.hairline}px; background: {border}; margin: {s.x1}px {s.x2 - 2}px; }}
QMenu::icon {{ padding-left: {s.x2 - 2}px; }}

/* abas de painel: fila de {m.panel_tabs} px, aba de {m.tab} px com sublinhado no destaque */
QTabWidget::pane {{ border: 0; border-top: {m.hairline}px solid {border}; background: {panel}; }}
QTabBar::tab {{ background: transparent; color: {dim}; border: 0; border-bottom: {m.accent_bar}px solid transparent; min-height: {tab_box}px; padding: {tab_top}px 0 0 0; margin: 0 {s.x2}px; font-size: {f.body}px; font-weight: 500; }}
QTabBar::tab:first {{ margin-left: {s.x3 + 2}px; }}
QTabBar::tab:selected {{ color: {strong}; border-bottom-color: {accent}; }}
QTabBar::tab:hover:!selected {{ color: {text}; }}
/* abas de documento ({m.document_tabs} px): traço no destaque em cima, como no design */
QTabBar#documents {{ background: {bg}; border-bottom: {m.hairline}px solid {border}; }}
QTabBar#documents::tab {{ background: {bg}; color: {dim}; margin: 0; min-height: {doc_tab_box}px; padding: 0 {s.x2}px 0 {s.x3}px; border: 0; border-right: {m.hairline}px solid {border}; border-top: {m.accent_bar}px solid transparent; font-size: {f.body}px; font-weight: 400; }}
QTabBar#documents::tab:first {{ margin-left: 0; }}
QTabBar#documents::tab:selected {{ background: {t.editor}; color: {strong}; border-top-color: {accent}; }}
QTabBar#documents::tab:hover:!selected {{ color: {text}; }}
QLabel#sectionTitle {{ color: {strong}; font-size: {f.label}px; font-weight: 600; padding: 0 {s.x3}px; }}
QFrame#hairline {{ background: {border}; border: 0; }}

QDockWidget {{ font-size: {f.section}px; font-weight: 600; }}
QDockWidget::title {{ background: {bg}; color: {dim}; padding: {s.x2 - 1}px {s.x3}px {s.x1 + 1}px {s.x3}px; }}
QDockWidget > QWidget {{ border-left: {m.hairline}px solid {border}; }}
QWidget#panelFooter {{ background: {panel}; border-top: {m.hairline}px solid {border}; }}
QScrollArea#swatchScroll, QScrollArea#swatchScroll > QWidget > QWidget {{ background: {panel}; }}
QMainWindow::separator, QSplitter::handle {{ background: {border}; width: {m.hairline + 2}px; height: {m.hairline + 2}px; }}
QMainWindow::separator:hover, QSplitter::handle:hover {{ background: {accent}; }}

/* campos ({m.field} px) */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {{ background: {field}; border: {m.hairline}px solid {control}; border-radius: {r.sm}px; padding: 0 {m.field_pad}px; min-height: {field_box}px; selection-background-color: {accent}; selection-color: {t.on_accent}; }}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {{ border-color: {accent}; }}
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {{ width: 0; height: 0; }}
QSpinBox QLineEdit, QDoubleSpinBox QLineEdit {{ border: 0; padding: 0; background: transparent; }}
QComboBox::drop-down {{ border: 0; width: {m.icon_small + s.x1}px; }}
QComboBox QAbstractItemView {{ background: {raised}; border: {m.hairline}px solid {control}; selection-background-color: {selected}; selection-color: {strong}; outline: 0; }}
QTabBar::close-button {{ image: url("{(ROOT/'assets/close.svg').as_posix()}"); width: {m.checker}px; height: {m.checker}px; border-radius: {r.xs - 1}px; }}
QTabBar::close-button:hover {{ background: {hover}; }}

/* botões ({m.button} px): secundário com contorno, principal no violeta da marca */
QPushButton {{ background: {surface}; border: {m.hairline}px solid {control}; border-radius: {r.sm}px; min-height: {button_box}px; padding: 0 {s.x3 + 2}px; font-weight: 500; color: {strong}; }}
QPushButton:hover {{ background: {hover}; }}
QPushButton:pressed {{ background: {selected}; }}
QPushButton:checked, QPushButton:checked:hover {{ background: {selected}; border-color: {accent}; }}
QPushButton#primary, QPushButton:default {{ background: {t.primary}; color: {t.on_accent}; border-color: {t.primary}; font-weight: 600; }}
QPushButton#primary:hover, QPushButton:default:hover {{ background: {t.primary_hover}; border-color: {t.primary_hover}; }}
QPushButton:disabled {{ color: {dim}; background: {surface}; }}
QPushButton#link {{ background: transparent; border: 0; color: {t.link}; padding: 0 {s.x2}px; text-align: left; font-size: {f.title}px; font-weight: 400; min-height: {m.button}px; }}
QPushButton#link:hover {{ background: {hover}; }}
QPushButton#card {{ background: {surface}; border: {m.hairline}px solid transparent; border-radius: {r.lg}px; padding: {s.x2}px {s.x1}px; }}
QPushButton#card:hover {{ background: {hover}; border-color: {control}; }}
QLabel#kbd {{ color: {dim}; background: {surface}; border: {m.hairline}px solid {control}; border-radius: {r.xs}px; padding: 0 {s.x1 + 1}px; font-family: "Consolas"; font-size: {f.kbd}px; }}
QLabel#welcomeSection {{ color: {strong}; font-size: {f.title + 1}px; font-weight: 600; }}
QLabel#linkText {{ color: {t.link}; font-size: {f.title}px; }}
QLabel#keyHint {{ color: {dim}; font-family: "Consolas"; font-size: {f.kbd}px; }}
QLabel#cardSize {{ color: {dim}; font-family: "Consolas"; font-size: {f.kbd}px; }}
QLabel#subtitle {{ color: {dim}; font-size: {f.title + 1}px; }}
QFrame#shortcutRow {{ border: 0; border-bottom: {m.hairline}px solid {border}; }}

/* tela inicial: barra lateral de {m.home_sidebar} px e tabela de recentes */
QWidget#homeSidebar {{ background: {bg}; border-right: {m.hairline}px solid {border}; }}
QPushButton#sidebarItem {{ background: transparent; border: 0; border-radius: {r.chip}px; color: {text}; text-align: left; padding: 0 {s.x3}px; font-weight: 400; }}
QPushButton#sidebarItem:hover {{ background: {hover}; color: {strong}; }}
QPushButton#sidebarItem:checked {{ background: {selected}; color: {strong}; }}
QLabel#homeTitle {{ color: {strong}; font-size: {f.home_title}px; font-weight: 600; }}
QLabel#homeSection {{ color: {strong}; font-size: {f.home_section}px; font-weight: 600; }}
QLabel#homeHint {{ color: {dim}; font-size: {f.body}px; }}
QTreeWidget#recentTable {{ background: {t.editor}; border: 0; outline: 0; font-size: {f.table}px; }}
QTreeWidget#recentTable::item {{ height: {m.recent_row - m.hairline}px; border-bottom: {m.hairline}px solid {border}; padding: 0 {s.x3}px; color: {dim}; }}
QTreeWidget#recentTable::item:hover {{ background: {hover}; }}
QTreeWidget#recentTable::item:selected {{ background: {selected}; }}
QTreeWidget#recentTable QHeaderView::section {{ background: {t.editor}; color: {dim}; border: 0; border-bottom: {m.hairline}px solid {border}; height: {m.recent_head - m.hairline}px; padding: 0 {s.x3}px; font-size: {f.label}px; font-weight: 500; }}
QTreeWidget#recentTable::branch {{ background: transparent; }}

QListWidget {{ background: {panel}; border: 0; outline: 0; }}
QListWidget::item {{ padding: {s.x1}px; border: 0; border-radius: {r.chip}px; }}
QListWidget::item:selected {{ background: {selected}; color: {strong}; }}
QListWidget::item:hover:!selected {{ background: {hover}; }}
QListWidget::indicator {{ width: {m.icon}px; height: {m.icon}px; }}
QListWidget::indicator:checked {{ image: url("{(ROOT/'assets/visible.svg').as_posix()}"); }}
QListWidget::indicator:unchecked {{ image: url("{(ROOT/'assets/hidden.svg').as_posix()}"); }}
QListWidget#commandList::item {{ padding: {s.x1 + 1}px {s.x2}px; }}
/* lista de camadas: linha de {m.layer_row} px com miniatura de {m.layer_thumb_w} × {m.layer_thumb_h} */
QListWidget#layerList::item {{ min-height: {m.layer_row - 2 * s.x1}px; padding: {s.x1}px {s.x3 - 2}px {s.x1}px {s.x2 - 2}px; }}
QListWidget#layerList::item:selected {{ background: {selected}; color: {strong}; }}
QScrollBar:vertical {{ background: transparent; width: {m.icon - s.x1 // 2}px; margin: 0; }}
QScrollBar:horizontal {{ background: transparent; height: {m.icon - s.x1 // 2}px; margin: 0; }}
QScrollBar::handle:vertical {{ background: {control}; min-height: {m.small_button}px; border-radius: {r.xs}px; margin: 1px 2px; }}
QScrollBar::handle:horizontal {{ background: {control}; min-width: {m.small_button}px; border-radius: {r.xs}px; margin: 2px 1px; }}
QScrollBar::handle:hover {{ background: {dim}; }}
QScrollBar::add-line, QScrollBar::sub-line {{ width: 0; height: 0; }}
QScrollBar::add-page, QScrollBar::sub-page {{ background: transparent; }}

/* barra de status ({m.status_bar} px) */
QStatusBar {{ background: {bg}; border-top: {m.hairline}px solid {border}; min-height: {m.status_bar - m.hairline}px; max-height: {m.status_bar - m.hairline}px; }}
QStatusBar::item {{ border: 0; }}
QStatusBar QLabel {{ color: {dim}; font-size: {f.label}px; padding: 0 {s.x2}px; }}
QStatusBar QPushButton {{ border: 0; border-radius: 0; padding: 0 {s.x2}px; color: {dim}; font-size: {f.label}px; background: transparent; min-height: 0; font-weight: 400; }}
QStatusBar QPushButton:hover {{ background: {hover}; color: {text}; }}

QLabel#muted {{ color: {dim}; }}
QPlainTextEdit {{ background: {field}; color: {text}; border: {m.hairline}px solid {control}; border-radius: {r.sm}px; padding: {s.x2 - 2}px; }}
QPlainTextEdit:focus {{ border-color: {accent}; }}
QLabel#headline {{ font-size: {f.display}px; font-weight: 700; color: {strong}; }}
QSlider::groove:horizontal {{ height: {m.accent_bar}px; background: {control}; border-radius: {m.accent_bar // 2}px; }}
QSlider::sub-page:horizontal {{ background: {accent}; border-radius: {m.accent_bar // 2}px; }}
QSlider::handle:horizontal {{ background: {strong}; width: {m.checker}px; height: {m.checker}px; margin: -{(m.checker - m.accent_bar) // 2}px 0; border-radius: {m.checker // 2}px; }}

/* diálogos do design: cabeçalho de {m.options_bar} px e rodapé com {s.x3}/{s.x4} de recuo */
QWidget#dialogNav {{ background: {bg}; border-right: {m.hairline}px solid {border}; }}
QPushButton#navItem {{ background: transparent; border: 0; border-radius: {r.sm}px; text-align: left; padding: 0 {s.x3 - 2}px; min-height: {m.field}px; color: {dim}; font-size: {f.body}px; font-weight: 400; }}
QPushButton#navItem:hover {{ background: {hover}; color: {text}; }}
QPushButton#navItem:checked {{ background: {selected}; color: {strong}; border-color: transparent; }}
/* o cartão tem conteúdo próprio: sem min-height aqui, a regra geral de QPushButton
   sobrescreveria a altura mínima do widget e o cartão fecharia */
QPushButton#chipToggle {{ padding: 0; min-height: 0; border-radius: {r.control}px; font-weight: 600; }}
QPushButton#chipToggle:checked {{ background: {accent_soft}; border-color: {accent_line}; color: {accent}; }}
QPushButton#colorControl {{ padding: 0; min-height: {m.segment - 2 * m.hairline}px; max-height: {m.segment - 2 * m.hairline}px; border-radius: {r.control}px; }}
QPushButton#presetCard {{ background: {surface}; border: {m.hairline}px solid transparent; border-radius: {r.lg}px; padding: 0; min-height: {m.preset_card - 2 * m.hairline}px; }}
QPushButton#presetCard:hover {{ border-color: {control}; }}
QPushButton#presetCard:checked {{ background: {accent_soft}; border-color: {accent_line}; }}
QLabel#cardName {{ font-weight: 600; color: {strong}; }}
QWidget#sidePanel {{ border-left: {m.hairline}px solid {border}; }}
QWidget#dialogFooter {{ border-top: {m.hairline}px solid {border}; }}
QLabel#fieldLabel {{ color: {dim}; font-size: {f.label}px; }}
QLabel#readonlyField {{ background: {field}; border: {m.hairline}px solid {control}; border-radius: {r.sm}px; padding: 0 {m.field_pad}px; min-height: {field_box}px; color: {dim}; }}
QPushButton#swatch {{ background: transparent; border: {m.hairline}px solid transparent; border-radius: {r.control}px; padding: {s.x1 // 2}px; min-height: 0; }}
QPushButton#swatch:checked {{ border-color: {accent}; }}
QPushButton#swatch:hover:!checked {{ border-color: {control}; }}
QFrame#segmented {{ background: {field}; border: {m.hairline}px solid {control}; border-radius: {r.chip}px; }}
QPushButton#segment {{ background: transparent; border: 0; border-radius: {r.control}px; color: {dim}; font-weight: 500; min-height: {segment_box}px; padding: 0 {s.x3 - 2}px; }}
QPushButton#segment:hover:!checked {{ color: {text}; background: transparent; }}
QPushButton#segment:checked {{ background: {surface}; color: {strong}; border: {m.hairline}px solid {control}; }}
QWidget#previewArea {{ background: {t.canvas}; }}
QWidget#previewFooter {{ background: {bg}; border-top: {m.hairline}px solid {border}; }}
QWidget#previewFooter QLabel {{ color: {dim}; }}
QLabel#prefsHeading {{ color: {strong}; font-size: {f.heading}px; font-weight: 600; }}
QLabel#groupTitle {{ color: {dim}; font-size: {f.section}px; font-weight: 600; }}
QLabel#settingHelp {{ color: {dim}; }}
QLineEdit#settingsSearch {{ border-color: {accent}; padding-left: {s.x2 - 2}px; }}
QToolButton#themeCard {{ border: {m.hairline}px solid {border}; border-radius: {r.lg}px; padding: {s.x2 - 2}px; background: transparent; }}
QToolButton#themeCard:hover {{ border-color: {control}; background: transparent; }}
QToolButton#themeCard:checked {{ border-color: {accent}; background: transparent; }}
QToolButton#accentDot {{ border: {m.accent_bar}px solid transparent; border-radius: {r.pill}px; padding: {s.x1 // 2}px; background: transparent; }}
QToolButton#accentDot:hover {{ border-color: {control}; background: transparent; }}
QToolButton#accentDot:checked {{ border-color: {strong}; background: transparent; }}
""")
