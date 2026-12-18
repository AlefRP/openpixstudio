"""Barra de opções da ferramenta ativa. Os controles só emitem valores; quem muda o
estado do editor é o coordenador (window.py).

Campos numéricos são compactos e o rótulo deles é "arrastável": arrastar o rótulo
para os lados muda o valor, como nos editores de imagem; a roda do mouse também.
Opções menos usadas da ponta (forma, ângulo, redondeza, suavização e pressão) ficam
num painel suspenso, para a barra caber em telas estreitas.

O tipo e a faixa de cada opção vêm do catálogo do motor (`engine.settings()`); aqui
ficam o rótulo, a escala em que o controle mostra o valor, a ordem e quais
ferramentas mostram o quê.
"""

from PySide6.QtCore import QPoint, QPointF, QSignalBlocker, QSize, Qt, Signal
from PySide6.QtGui import QColor, QPainter, QPen
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QMenu,
    QSizePolicy,
    QSpinBox,
    QToolBar,
    QToolButton,
    QWidget,
)

from ui.translations import tr
from ui.components.gradient_editor import gradient_icon, two_colors, unit
from ui.components.toolbox import TOOL_LAYOUT
from ui.native import (
    CMD,
    TONE_RANGES,
    TOOLS,
    TOOL_BG_ERASER,
    TOOL_BLUR,
    TOOL_BRUSH,
    TOOL_BUCKET,
    TOOL_BURN,
    TOOL_CLONE,
    TOOL_COLOR_REPLACE,
    TOOL_DIRECT_SELECT,
    TOOL_CROP,
    TOOL_DODGE,
    TOOL_ERASER,
    TOOL_EYEDROPPER,
    TOOL_GRADIENT,
    TOOL_HAND,
    TOOL_HEAL,
    TOOL_HISTORY_BRUSH,
    TOOL_LASSO,
    TOOL_MAGIC_ERASER,
    TOOL_MAGIC_WAND,
    TOOL_MAGNETIC_LASSO,
    TOOL_MARQUEE_ELLIPSE,
    TOOL_MARQUEE_RECT,
    TOOL_MOVE,
    TOOL_PATCH,
    TOOL_PATTERN_STAMP,
    TOOL_PEN,
    TOOL_PENCIL,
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
    TOOL_ZOOM,
)
from ui.style import icon
from ui.themes import tokens

FIELD_HEIGHT = 24

# Ferramentas por grupo de opções (nomes de ToolId, em ui/native.py).
PAINT_TOOLS = (TOOL_BRUSH, TOOL_PENCIL, TOOL_ERASER, TOOL_CLONE, TOOL_HISTORY_BRUSH, TOOL_BG_ERASER,
               TOOL_COLOR_REPLACE, TOOL_PATTERN_STAMP)
HEAL_TOOLS = (TOOL_SPOT_HEAL, TOOL_HEAL)
RETOUCH_TOOLS = (TOOL_DODGE, TOOL_BURN, TOOL_SPONGE, TOOL_BLUR, TOOL_SHARPEN, TOOL_SMUDGE)
BRUSH_TOOLS = PAINT_TOOLS + HEAL_TOOLS + RETOUCH_TOOLS
SELECTION_TOOLS = (TOOL_MARQUEE_RECT, TOOL_MARQUEE_ELLIPSE, TOOL_LASSO, TOOL_MAGIC_WAND, TOOL_POLYGON_LASSO,
                   TOOL_PEN, TOOL_MAGNETIC_LASSO, TOOL_QUICK_SELECT)
SHAPE_TOOLS = (TOOL_SHAPE_RECT, TOOL_SHAPE_ELLIPSE, TOOL_SHAPE_LINE, TOOL_SHAPE_POLYGON)
SYMMETRY_TOOLS = (TOOL_BRUSH, TOOL_PENCIL, TOOL_ERASER)  # pincel, lápis e borracha (especificacao/19)
SYMMETRY_CHOICES = ("Desligada", "Vertical", "Horizontal", "Vertical e horizontal")  # PX_SYMMETRY_* 0..3

# No retoque, a "opacidade" do pincel é a força do efeito: (rótulo, como citá-la).
STRENGTH = {
    TOOL_DODGE: ("Exposição", "a exposição"),
    TOOL_BURN: ("Exposição", "a exposição"),
    TOOL_SPONGE: ("Fluxo", "o fluxo"),
    TOOL_BLUR: ("Intensidade", "a intensidade"),
    TOOL_SHARPEN: ("Intensidade", "a intensidade"),
    TOOL_SMUDGE: ("Intensidade", "a intensidade"),
}


def tool_group(tool):
    """Ferramentas do mesmo grupo da barra lateral (as que dividem o atalho)."""
    for entry in TOOL_LAYOUT:
        if isinstance(entry, tuple) and tool in entry:
            return entry
    return (tool,)


class ChevronButton(QToolButton):
    """Botão com uma seta à direita, desenhada no tom do tema (a do estilo fica oculta)."""

    def __init__(self, light, parent=None):
        super().__init__(parent)
        self.light = light

    def paintEvent(self, event):
        super().paintEvent(event)
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        pen = QPen(QColor(tokens(self.light).muted), 1.6)
        pen.setCapStyle(Qt.PenCapStyle.RoundCap)
        p.setPen(pen)
        x, y = self.width() - 13, self.height() / 2 - 1.5
        p.drawPolyline([QPointF(x, y), QPointF(x + 3.5, y + 3.5), QPointF(x + 7, y)])


class ToolChip(ChevronButton):
    """Ícone e nome da ferramenta ativa com uma seta: abre as outras do grupo."""

    def __init__(self, tool, light, parent=None):
        super().__init__(light, parent)
        self.setObjectName("toolChip")
        name, symbol, key = TOOLS[tool]
        self.setToolButtonStyle(Qt.ToolButtonStyle.ToolButtonTextBesideIcon)
        self.setIcon(icon(symbol, light))
        self.setIconSize(QSize(17, 17))
        self.setText(tr(name))
        self.setToolTip(f"{tr(name)} ({key})")
        self.setAccessibleName(tr("Ferramenta: {nome}").format(nome=tr(name)))
        self.setPopupMode(QToolButton.ToolButtonPopupMode.InstantPopup)


class OptionsPanel(QFrame):
    """Painel suspenso com rótulo e campo por linha; fecha ao clicar fora, como um menu."""

    def __init__(self, parent):
        super().__init__(parent, Qt.WindowType.Popup)
        self.setObjectName("optionsPanel")
        self.grid = QGridLayout(self)
        self.grid.setContentsMargins(12, 10, 12, 12)
        self.grid.setHorizontalSpacing(12)
        self.grid.setVerticalSpacing(6)

    def add_row(self, label, field=None):
        row = self.grid.rowCount()
        if field is None:
            self.grid.addWidget(label, row, 0, 1, 2)
        else:
            self.grid.addWidget(label, row, 0)
            self.grid.addWidget(field, row, 1)

    def open_below(self, anchor):
        self.adjustSize()
        pos = anchor.mapToGlobal(QPoint(0, anchor.height() + 2))
        screen = anchor.screen()
        if screen is not None:  # não passar da borda da tela
            area = screen.availableGeometry()
            pos.setX(max(area.left(), min(pos.x(), area.right() - self.width())))
        self.move(pos)
        self.show()


class ScrubLabel(QLabel):
    """Rótulo de um campo numérico: arrastar na horizontal ajusta o valor do campo."""

    def __init__(self, text, spin, parent=None):
        super().__init__(text, parent)
        self.spin = spin
        self.setObjectName("optionLabel")
        self.setCursor(Qt.CursorShape.SizeHorCursor)
        self.setToolTip(tr("Arraste para os lados para ajustar"))
        self._start_x = None
        self._start_value = 0

    def mousePressEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton:
            self._start_x = event.position().x()
            self._start_value = self.spin.value()

    def mouseMoveEvent(self, event):
        if self._start_x is None:
            return
        span = self.spin.maximum() - self.spin.minimum()
        per_pixel = max(1.0, span / 300)  # faixas largas andam mais rápido
        if event.modifiers() & Qt.KeyboardModifier.ShiftModifier:
            per_pixel = max(1.0, per_pixel / 4)  # Shift: ajuste fino
        self.spin.setValue(round(self._start_value + (event.position().x() - self._start_x) * per_pixel))

    def mouseReleaseEvent(self, event):
        self._start_x = None


def tool_gradient(state):
    """Paradas que a ferramenta Degradê vai usar, para a prévia (sem a inversão)."""
    settings = state["settings"]
    stops = settings.get("gradient_stops") or []
    if len(stops) >= 2:
        return stops
    fg = unit(state.get("fg", (0, 0, 0)))
    end = unit(state.get("fg", (0, 0, 0)), 0.0) if settings.get("transparent") else unit(state.get("bg", (255,) * 3))
    return two_colors(fg, end)


class ToolOptionsBar(QToolBar):
    settingChanged = Signal(str, float)
    toolRequested = Signal(int)
    gradientEditRequested = Signal()  # o coordenador abre o editor de degradê

    def __init__(self, actions, settings_info, parent=None):
        super().__init__(tr("Opções da ferramenta"), parent)
        self.setObjectName("options")
        self.setMovable(False)
        self.setIconSize(QSize(18, 18))
        self.actions_by_id = actions
        self.info = {item["name"]: item for item in settings_info}  # catálogo do motor: tipo e faixa
        self._key = None
        self.controls = {}
        self.panels = []
        # prévias das bibliotecas, dadas pelo coordenador: número/índice → QIcon (ou None)
        self.tip_icon = None
        self.pattern_icon = None
        self.gradient_button = None
        # predefinições de pincel: o coordenador preenche o menu ao abrir, preset_menu(menu, tool)
        self.preset_menu = None
        self.preset_button = None

    def invalidate(self):
        self._key = None

    # ---- montagem ----

    def sync(self, state, light):
        tool, settings = state["tool"], state["settings"]
        library = state.get("library", {"tips": 0, "patterns": []})
        # o modo da forma muda os controles (Nova camada só em Pixels): reconstrói a barra
        mode = (bool(settings.get("shape_vector")) if tool in SHAPE_TOOLS
                else bool(settings.get("pen_shape")) if tool == TOOL_PEN else None)
        key = (tool, light, library["tips"], tuple(library["patterns"]), mode)
        if key != self._key:
            self._key = key
            self._build(tool, settings, light, library)
        for name, (control, multiplier) in self.controls.items():
            if control.hasFocus():
                continue
            with QSignalBlocker(control):
                if isinstance(control, QSpinBox):
                    control.setValue(round(settings[name] * multiplier))
                elif isinstance(control, QCheckBox):
                    control.setChecked(bool(settings[name]))
                else:
                    control.setCurrentIndex(settings[name])
        if "min_size" in self.controls:  # só vale com a pressão controlando o tamanho
            self.controls["min_size"][0].setEnabled(bool(settings["pressure_size"]))
        if self.gradient_button is not None:
            self.gradient_button.setIcon(gradient_icon(tool_gradient(state), light, 64, 16))
        if "transparent" in self.controls:  # com paradas, a transparência vem delas
            self.controls["transparent"][0].setEnabled(len(settings.get("gradient_stops") or []) < 2)

    def _build(self, tool, settings, light, library):
        self.clear()
        self.controls = {}
        self.panels = []
        self.gradient_button = None
        self.preset_button = None
        self.addWidget(self._tool_chip(tool, light))
        self.addSeparator()
        if tool in BRUSH_TOOLS and self.preset_menu is not None:
            self._preset_choice(tool, light)
        if tool in BRUSH_TOOLS:
            self.number("size", "Tamanho", settings, unit=" px")
            if tool != TOOL_PENCIL:
                self.number("hardness", "Dureza", settings, percent=True)
        if tool in PAINT_TOOLS:
            self.number("opacity", "Opacidade", settings, percent=True)
            if tool != TOOL_PENCIL:
                self.number("flow", "Fluxo", settings, percent=True)
            self.number("spacing", "Espaçamento", settings, percent=True)
        if tool in RETOUCH_TOOLS:
            self.number("opacity", STRENGTH[tool][0], settings, percent=True)
        if tool in (TOOL_DODGE, TOOL_BURN):
            self.combo("range", TONE_RANGES, settings, label="Faixa")
        if tool == TOOL_SPONGE:
            self.combo("saturate", ["Dessaturar", "Saturar"], settings, label="Modo")
        if tool == TOOL_SMUDGE:
            self.check("finger", "Pintura com o dedo", settings)
        if tool in (TOOL_BG_ERASER, TOOL_COLOR_REPLACE):
            self.number("tolerance", "Tolerância", settings)
            self.check("contiguous", "Contígua", settings)
            self.combo("sample_once", ["Contínua", "Uma vez"], settings, label="Amostra")
        if tool == TOOL_BG_ERASER:
            self.check("protect_fg", "Proteger a cor da frente", settings)
        if tool == TOOL_PATTERN_STAMP:
            self._pattern_choice(settings, library)
            self.check("aligned", "Alinhado", settings)
        if tool in BRUSH_TOOLS:
            self._tip_panel(tool, settings, light, library)
        if tool in SYMMETRY_TOOLS:
            self.combo("symmetry", SYMMETRY_CHOICES, settings, label="Simetria")
        if tool == TOOL_HISTORY_BRUSH:
            self.hint("Marque a origem na coluna à esquerda do painel Histórico")
        if tool == TOOL_MAGIC_ERASER:
            self.number("tolerance", "Tolerância", settings)
            self.check("contiguous", "Contígua", settings)
            self.check("all_layers", "Todas as camadas", settings)
            self.number("fill_opacity", "Opacidade", settings, percent=True)
        if tool == TOOL_RED_EYE:
            self.number("pupil", "Tamanho da pupila", settings, percent=True)
            self.number("darken", "Escurecer", settings, percent=True)
            self.hint("Clique no olho ou arraste em volta dele")
        if tool == TOOL_QUICK_SELECT:
            self.number("size", "Tamanho", settings, unit=" px")
            self.check("all_layers", "Todas as camadas", settings)
        if tool == TOOL_MAGNETIC_LASSO:
            self.number("lasso_width", "Largura", settings, unit=" px")
            self.number("lasso_contrast", "Contraste", settings, percent=True)
            self.number("lasso_frequency", "Frequência", settings)
        if tool in (TOOL_CLONE, TOOL_HEAL):
            self.hint("Alt + clique define a origem")
        if tool == TOOL_SPOT_HEAL:
            self.hint("Pinte sobre a imperfeição e solte")
        if tool == TOOL_PATCH:
            self.hint("Selecione a área e arraste a seleção até uma área boa")
        if tool == TOOL_PEN:
            self.combo("pen_shape", ["Seleção", "Forma"], settings, label="Modo")
        if tool in SELECTION_TOOLS and not (tool == TOOL_PEN and settings["pen_shape"]):
            self.combo("selection", ["Nova seleção", "Adicionar", "Subtrair", "Interseção"], settings)
        if tool in (TOOL_MAGIC_WAND, TOOL_BUCKET):
            self.number("tolerance", "Tolerância", settings)
            self.check("contiguous", "Contígua", settings)
        if tool in (TOOL_MAGIC_WAND, TOOL_EYEDROPPER, TOOL_BUCKET):
            self.check("all_layers", "Todas as camadas", settings)
        if tool == TOOL_BUCKET:
            self.number("fill_opacity", "Opacidade", settings, percent=True)
        if tool == TOOL_GRADIENT:
            self._gradient_choice()
            self.combo("gradient", ["Linear", "Radial", "Angular", "Refletido", "Losango"], settings)
            self.number("fill_opacity", "Opacidade", settings, percent=True)
            self.check("reverse", "Inverter", settings)
            self.check("transparent", "Frente → transparente", settings)
        if tool == TOOL_CROP:
            self.addAction(self.actions_by_id[CMD["CROP_APPLY"]])
            self.addAction(self.actions_by_id[CMD["CROP_CANCEL"]])
        if tool in (TOOL_HAND, TOOL_ZOOM):
            self.addAction(self.actions_by_id[CMD["ZOOM_FIT"]])
            self.addAction(self.actions_by_id[CMD["ZOOM_ACTUAL"]])
        if tool == TOOL_MOVE:
            self.hint("Arraste a camada ativa · Shift + setas: 10 px")
        if tool == TOOL_POLYGON_LASSO:
            self.hint("Enter ou clique duplo fecha · Esc cancela · Backspace volta um vértice")
        if tool == TOOL_MAGNETIC_LASSO:
            self.hint("Clique e contorne · Enter fecha · Esc cancela · Backspace volta uma âncora")
        if tool == TOOL_QUICK_SELECT:
            self.hint("Pinte sobre a área · Alt subtrai")
        if tool in SHAPE_TOOLS:
            self.combo("shape_vector", ["Pixels", "Forma"], settings, label="Modo")
            self.number("shape_opacity", "Opacidade", settings, percent=True)
            if tool == TOOL_SHAPE_LINE:
                self.number("line_width", "Largura", settings, unit=" px")
            if tool == TOOL_SHAPE_RECT:
                self.number("corner_radius", "Cantos", settings, unit=" px")
            if tool == TOOL_SHAPE_POLYGON:
                self.number("sides", "Lados", settings)
                self.number("star", "Estrela", settings, percent=True)
            if not settings["shape_vector"]:  # a forma sempre ganha a própria camada
                self.check("new_layer", "Nova camada", settings)
            if tool == TOOL_SHAPE_POLYGON:
                self.hint("Cor da frente · do centro para fora · Shift: 15°")
            else:
                self.hint("Cor da frente · Shift: proporção · Alt: do centro")
        if tool == TOOL_PEN:
            self.hint("Arraste para curvar · Enter ou clique no 1º ponto " +
                      ("cria a forma com a cor da frente" if settings["pen_shape"] else "vira seleção") + " · Esc cancela")
        if tool == TOOL_DIRECT_SELECT:
            self.hint("Arraste pontos e alças · Alt: alças soltas · dentro da forma: mover · Delete apaga o ponto")
        self._add_export()

    def _tool_chip(self, tool, light):
        """Ícone e nome da ferramenta; a seta lista as outras ferramentas do grupo."""
        chip = ToolChip(tool, light)
        menu = QMenu(chip)
        for index in tool_group(tool):
            name, symbol, key = TOOLS[index]
            action = menu.addAction(icon(symbol, light), f"{tr(name)}\t{key}")  # \t: só o texto do atalho
            action.setCheckable(True)
            action.setChecked(index == tool)
            action.triggered.connect(lambda checked=False, i=index: self.toolRequested.emit(i))
        chip.setMenu(menu)
        return chip

    def _tip_panel(self, tool, settings, light, library):
        """Ponta (forma, ângulo e redondeza), suavização do traço e o que a pressão da caneta controla."""
        panel = self.popup("Ponta", "Ponta, suavização e pressão da caneta", light)
        shapes = [tr("Redonda")] + [tr("Ponta {n}").format(n=n) for n in range(1, library["tips"] + 1)]
        icons = [None] + [self.tip_icon(n) if self.tip_icon else None for n in range(1, library["tips"] + 1)]
        self.combo("tip", shapes, settings, label="Forma", panel=panel, icons=icons, translated=True)
        self.number("angle", "Ângulo", settings, unit="°", panel=panel)
        self.number("roundness", "Redondeza", settings, percent=True, panel=panel)
        self.number("smoothing", "Suavização", settings, percent=True, panel=panel)
        self.check("pressure_size", "Pressão controla o tamanho", settings, panel=panel)
        self.number("min_size", "Tamanho mínimo", settings, percent=True, panel=panel)
        strength = STRENGTH[tool][1] if tool in STRENGTH else "a opacidade"
        # A frase é chave; o que varia entra depois, senão a frase montada não
        # estaria no catálogo.
        self.check("pressure_opacity", "Pressão controla {forca}", settings, panel=panel,
                   label_args={"forca": tr(strength)})

    def _pattern_choice(self, settings, library):
        """Padrão do carimbo de padrão; sem nenhum, a dica de como definir."""
        names = library["patterns"]
        if not names:
            self.hint("Defina um padrão em Editar > Definir padrão")
            return
        icons = [self.pattern_icon(i) if self.pattern_icon else None for i in range(len(names))]
        # Nome de padrão é do usuário (Editar > Definir padrão): não se traduz.
        self.combo("pattern", names, settings, label="Padrão", icons=icons, translated=True)

    def _preset_choice(self, tool, light):
        """Menu de predefinições do pincel; o conteúdo vem do coordenador a cada abertura."""
        button = ChevronButton(light)
        button.setObjectName("optionPopup")
        button.setText(tr("Predefinições"))
        button.setToolTip(tr("Predefinições de pincel"))
        button.setAccessibleName(tr("Predefinições de pincel"))
        button.setFixedHeight(FIELD_HEIGHT)
        menu = QMenu(button)
        menu.aboutToShow.connect(lambda: (menu.clear(), self.preset_menu(menu, tool)))
        button.clicked.connect(lambda: menu.popup(button.mapToGlobal(QPoint(0, button.height()))))
        box, row = self._group()
        row.addWidget(button)
        self.addWidget(box)
        self.preset_button = button
        self.preset_button.menu_widget = menu

    def _gradient_choice(self):
        """Prévia do degradê; o clique pede o editor de paradas."""
        button = QToolButton()
        button.setObjectName("gradientPreview")
        button.setIconSize(QSize(64, 16))
        button.setFixedHeight(FIELD_HEIGHT)
        button.setToolTip(tr("Editar degradê…"))
        button.setAccessibleName(tr("Editar degradê"))
        button.clicked.connect(self.gradientEditRequested)
        box, row = self._group()
        row.addWidget(button)
        self.addWidget(box)
        self.gradient_button = button

    def popup(self, text, tooltip, light):
        """Botão da barra que abre um painel suspenso; devolve o painel para receber campos."""
        button = ChevronButton(light)
        button.setObjectName("optionPopup")
        button.setText(tr(text))
        button.setToolTip(tr(tooltip))
        button.setAccessibleName(tr(tooltip))
        button.setFixedHeight(FIELD_HEIGHT)
        panel = OptionsPanel(button)
        button.clicked.connect(lambda: panel.open_below(button))
        box, row = self._group()
        row.addWidget(button)
        self.addWidget(box)
        self.panels.append(panel)
        return panel

    def _add_export(self):
        """Ação principal do design, sempre no fim da barra: Exportar."""
        spacer = QWidget()
        spacer.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Preferred)
        self.addWidget(spacer)
        action = self.actions_by_id[CMD["EXPORT"]]
        button = QToolButton()
        button.setObjectName("primaryTool")
        button.setText(tr("Exportar"))  # rótulo curto do design; a ação mantém o nome completo do menu
        shortcut = action.shortcut().toString()
        button.setToolTip(action.text() + (f" ({shortcut})" if shortcut else ""))
        button.setFixedHeight(26)
        button.setEnabled(action.isEnabled())
        button.clicked.connect(action.trigger)
        action.changed.connect(lambda: button.setEnabled(action.isEnabled()))
        self.addWidget(button)
        self.export_button = button

    def _group(self):
        box = QWidget()
        row = QHBoxLayout(box)
        row.setContentsMargins(6, 0, 6, 0)
        row.setSpacing(6)
        return box, row

    # ---- controles ----

    def _place(self, widgets, panel):
        """Põe os widgets de um controle na barra ou numa linha do painel suspenso."""
        if panel is not None:
            panel.add_row(*widgets)
            return
        box, row = self._group()
        for widget in widgets:
            row.addWidget(widget)
        self.addWidget(box)

    def _info(self, key, kinds):
        """A opção no catálogo do motor; erro claro se ela falta ou o controle não combina com o tipo."""
        info = self.info.get(key)
        if info is None or info["kind"] not in kinds:
            raise KeyError(f"opção `{key}` não está no catálogo do motor como {'/'.join(kinds)}: {info}")
        return info

    def number(self, key, label, settings, *, percent=False, unit="", panel=None):
        info = self._info(key, ("float", "int"))
        multiplier = 100 if percent else 1
        spin = QSpinBox()
        spin.setObjectName("optionField")
        spin.setRange(round(info["min"] * multiplier), round(info["max"] * multiplier))
        spin.setFixedSize(58, FIELD_HEIGHT)
        spin.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        spin.setAccelerated(True)  # setas da folha de estilo ficam ocultas; teclado e roda continuam
        spin.setSuffix(" %" if percent else unit)
        spin.setValue(round(settings[key] * multiplier))
        spin.valueChanged.connect(lambda value: self.settingChanged.emit(key, value / multiplier))
        spin.setAccessibleName(tr(label))
        self._place((ScrubLabel(tr(label), spin), spin), panel)
        self.controls[key] = (spin, multiplier)

    def check(self, key, label, settings, *, panel=None, label_args=None):
        """Caixa de marcar. `label_args`: o que entra no rótulo depois de traduzido."""
        self._info(key, ("bool",))
        control = QCheckBox(tr(label).format(**label_args) if label_args else tr(label))
        control.setChecked(bool(settings[key]))
        control.toggled.connect(lambda value: self.settingChanged.emit(key, float(value)))
        self._place((control,), panel)
        self.controls[key] = (control, 1)

    def combo(self, key, values, settings, *, label=None, panel=None, icons=None, translated=False):
        """Lista de opções. `translated`: os valores já vêm prontos (montados com número)."""
        self._info(key, ("int", "bool"))
        control = QComboBox()
        control.setObjectName("optionField")
        for index, value in enumerate(values):
            item_icon = icons[index] if icons and index < len(icons) else None
            text = value if translated else tr(value)
            if item_icon is not None:
                control.addItem(item_icon, text)
            else:
                control.addItem(text)
        control.setFixedHeight(FIELD_HEIGHT)
        control.setCurrentIndex(settings[key])
        control.currentIndexChanged.connect(lambda value: self.settingChanged.emit(key, float(value)))
        widgets = (control,)
        if label:
            caption = QLabel(tr(label))
            caption.setObjectName("optionCaption")
            control.setAccessibleName(tr(label))
            widgets = (caption, control)
        self._place(widgets, panel)
        self.controls[key] = (control, 1)

    def hint(self, text):
        box, row = self._group()
        label = QLabel(tr(text))
        label.setObjectName("muted")
        row.addWidget(label)
        self.addWidget(box)
