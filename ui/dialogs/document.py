"""Diálogos de criação e tamanho do documento.

Novo documento segue o design: categorias à esquerda, predefinições em cartões
no centro e, à direita, nome, tamanho (px, cm, mm ou polegadas pela resolução),
orientação, resolução e fundo. O diálogo só devolve a escolha; quem cria o
documento no motor é o coordenador (window.py).
"""

from PySide6.QtCore import QRectF, QSize, Qt
from PySide6.QtGui import QColor, QPainter, QPen, QPixmap
from PySide6.QtWidgets import (
    QButtonGroup,
    QCheckBox,
    QComboBox,
    QDialog,
    QDialogButtonBox,
    QDoubleSpinBox,
    QFormLayout,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QPushButton,
    QScrollArea,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.native import MAX_DIMENSION
from ui.style import checker_brush
from ui.themes import METRICS, SPACE, tokens

# (nome, largura, altura, ppi) por categoria.
PRESET_CATEGORIES = {
    "Foto": (
        ("Foto 10×15", 1800, 1200, 300),
        ("Foto 13×18", 2100, 1500, 300),
        ("Foto 20×25", 3000, 2400, 300),
        ("Quadrado", 2400, 2400, 300),
    ),
    "Impressão": (
        ("A4", 2480, 3508, 300),
        ("A5", 1748, 2480, 300),
        ("A3", 3508, 4961, 300),
        ("Carta", 2550, 3300, 300),
        ("Cartão de visita", 1063, 638, 300),
    ),
    "Ilustração": (
        ("Quadrado 2048", 2048, 2048, 72),
        ("Retrato 3:4", 2400, 3200, 150),
        ("Paisagem 16:9", 3840, 2160, 72),
        ("Pixel art 64", 64, 64, 72),
        ("Pixel art 256", 256, 256, 72),
    ),
    "Web": (
        ("Full HD", 1920, 1080, 72),
        ("Desktop", 1440, 900, 72),
        ("Banner web", 1440, 480, 72),
        ("Ícone", 512, 512, 72),
    ),
    "Celular": (
        ("Story", 1080, 1920, 72),
        ("Post quadrado", 1080, 1080, 72),
        ("Post retrato", 1080, 1350, 72),
        ("Tela de celular", 1170, 2532, 72),
    ),
    "Vídeo": (
        ("HD 720p", 1280, 720, 72),
        ("Full HD 1080p", 1920, 1080, 72),
        ("4K UHD", 3840, 2160, 72),
        ("Miniatura", 1280, 720, 72),
    ),
}
# "Recentes" sem histórico ainda: os formatos mais usados.
DEFAULT_RECENT = (
    ("Quadrado", 1080, 1080, 72),
    ("Story", 1080, 1920, 72),
    ("Retrato", 1080, 1350, 72),
    ("Full HD", 1920, 1080, 72),
    ("4K UHD", 3840, 2160, 72),
    ("A4", 2480, 3508, 300),
    ("Foto 10×15", 1800, 1200, 300),
    ("Banner web", 1440, 480, 72),
)
RECENT_LIMIT = 8
# (rótulo, abreviação, unidades por polegada, casas decimais); pixels não dependem da resolução.
UNITS = (
    ("Pixels", "px", None, 0),
    ("Centímetros", "cm", 2.54, 2),
    ("Milímetros", "mm", 25.4, 1),
    ("Polegadas", "pol", 1.0, 3),
)
PPI_RANGE = (1, 10000)
CARD_MIN_WIDTH = 132


def known_name(width, height, ppi):
    """Nome da predefinição com esse tamanho e resolução (para os recentes), ou um genérico."""
    for presets in (DEFAULT_RECENT,) + tuple(PRESET_CATEGORIES.values()):
        for name, w, h, p in presets:
            if (w, h, p) == (width, height, ppi):
                return name
    return "Personalizado"  # traduzido onde o nome aparece


def outline_pixmap(width, height, color, box=48, ratio=1.0):
    """Retângulo com a proporção do documento, para os cartões de formato."""
    pixmap = QPixmap(int(box * ratio), int(box * ratio))
    pixmap.setDevicePixelRatio(ratio)
    pixmap.fill(Qt.GlobalColor.transparent)
    scale = (box - 2) / max(width, height)
    w, h = max(3.0, width * scale), max(3.0, height * scale)
    painter = QPainter(pixmap)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    painter.setPen(QPen(QColor(color), 1.5))
    painter.drawRoundedRect(QRectF((box - w) / 2 + 0.75, (box - h) / 2 + 0.75, w - 1.5, h - 1.5), 2, 2)
    painter.end()
    return pixmap


def swatch_pixmap(fill, light, width=26, height=20, ratio=1.0):
    """Amostra de fundo; None desenha o xadrez de transparência."""
    pixmap = QPixmap(int(width * ratio), int(height * ratio))
    pixmap.setDevicePixelRatio(ratio)
    painter = QPainter(pixmap)
    if fill is None:
        painter.fillRect(0, 0, width, height, checker_brush(light, SPACE.x1 + 1))
    else:
        painter.fillRect(0, 0, width, height, QColor(*fill[:3]))
    painter.setPen(QColor(tokens(light).control_border))
    painter.drawRect(0, 0, width - 1, height - 1)
    painter.end()
    return pixmap


class PresetCard(QPushButton):
    def __init__(self, name, width, height, ppi, light, parent=None):
        super().__init__(parent)
        self.setObjectName("presetCard")
        self.setCheckable(True)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.preset = (name, width, height, ppi)
        self.setAccessibleName(f"{name}, {width} × {height} pixels, {ppi} ppi")
        self.setToolTip(f"{width} × {height} px · {ppi} ppi")
        self.setMinimumSize(CARD_MIN_WIDTH, METRICS.preset_card)
        column = QVBoxLayout(self)
        column.setContentsMargins(6, 14, 6, 10)
        column.setSpacing(6)
        self.outline = QLabel()
        self.outline.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.outline.setFixedHeight(METRICS.preset_outline)
        for widget, text, object_name in ((self.outline, None, None), (QLabel(), tr(name), "cardName"),
                                          (QLabel(), f"{width} × {height}", "cardSize")):
            widget.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
            widget.setAlignment(Qt.AlignmentFlag.AlignCenter)
            if text:
                widget.setText(text)
                widget.setObjectName(object_name)
            column.addWidget(widget)
        self.set_light(light)
        self.toggled.connect(lambda: self.set_light(self.light))

    def set_light(self, light):
        self.light = light
        t = tokens(light)
        _, width, height, _ = self.preset
        color = t.strong if self.isChecked() else t.muted
        self.outline.setPixmap(outline_pixmap(width, height, color, ratio=self.devicePixelRatioF() or 1.0))


class NewDocumentDialog(QDialog):
    """Escolha do novo documento. `spec()` devolve o que o motor precisa para criá-lo."""

    def __init__(self, parent=None, *, width=1920, height=1080, ppi=72, recent=(), background=(255, 255, 255),
                 light=False):
        super().__init__(parent)
        self.setWindowTitle(tr("Novo documento"))
        self.light = light
        self.resize(960, 600)
        self.setMinimumSize(640, 460)
        self.recent = [tuple(item) for item in recent][:RECENT_LIMIT]
        self.width_px, self.height_px, self.ppi = int(width), int(height), int(ppi)
        self.unit = 0
        self._syncing = False
        self.background_color = tuple(background)[:3]

        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        outer.setSpacing(0)
        body = QHBoxLayout()
        body.setSpacing(0)
        outer.addLayout(body, 1)
        body.addWidget(self._categories())
        self.scroll = QScrollArea()
        self.scroll.setWidgetResizable(True)
        self.scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        self.scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.grid_host = QWidget()
        self.grid_host.setObjectName("welcome")  # mesmo fundo do editor
        self.grid = QGridLayout(self.grid_host)
        self.grid.setContentsMargins(20, 18, 20, 18)
        self.grid.setSpacing(10)
        self.grid.setAlignment(Qt.AlignmentFlag.AlignTop)
        self.scroll.setWidget(self.grid_host)
        body.addWidget(self.scroll, 1)
        body.addWidget(self._fields())
        outer.addWidget(self._footer())

        self.cards = []
        self.card_group = QButtonGroup(self)
        self.card_group.setExclusive(False)  # sem cartão marcado quando o tamanho é personalizado
        self.show_category("Recentes")
        self._sync_fields()

    # ---- montagem ----

    def _categories(self):
        nav = QWidget()
        nav.setObjectName("dialogNav")
        nav.setFixedWidth(170)
        column = QVBoxLayout(nav)
        column.setContentsMargins(8, 12, 8, 12)
        column.setSpacing(1)
        self.category_buttons = {}
        group = QButtonGroup(self)
        for name in ("Recentes",) + tuple(PRESET_CATEGORIES):
            button = QPushButton(tr(name))
            button.setObjectName("navItem")
            button.setCheckable(True)
            button.clicked.connect(lambda checked=False, n=name: self.show_category(n))
            group.addButton(button)
            column.addWidget(button)
            self.category_buttons[name] = button
        column.addStretch(1)
        return nav

    def _label(self, text):
        label = QLabel(text)
        label.setObjectName("fieldLabel")
        return label

    def _field(self, layout, row, column, text, widget, span=1):
        box = QVBoxLayout()
        box.setSpacing(6)
        label = self._label(tr(text))
        label.setBuddy(widget)
        box.addWidget(label)
        box.addWidget(widget)
        layout.addLayout(box, row, column, 1, span)
        return label

    def _fields(self):
        panel = QWidget()
        panel.setObjectName("sidePanel")
        panel.setFixedWidth(290)
        grid = QGridLayout(panel)
        grid.setContentsMargins(18, 18, 18, 18)
        grid.setHorizontalSpacing(10)
        grid.setVerticalSpacing(14)
        self.name = QLineEdit()
        self.name.setPlaceholderText(tr("Sem título"))
        self.name.setMaxLength(120)
        self._field(grid, 0, 0, "Nome", self.name, span=2)
        self.width_field, self.height_field = QDoubleSpinBox(), QDoubleSpinBox()
        for spin, text, row_col in ((self.width_field, "Largura", (1, 0)), (self.height_field, "Altura", (1, 1))):
            spin.setAccelerated(True)
            spin.setKeyboardTracking(False)
            spin.valueChanged.connect(self._size_edited)
            self._field(grid, *row_col, text, spin)
        self.unit_box = QComboBox()
        self.unit_box.addItems([tr(label) for label, *_ in UNITS])
        self.unit_box.currentIndexChanged.connect(self._unit_changed)
        self._field(grid, 2, 0, "Unidade", self.unit_box)
        orientation = QWidget()
        row = QHBoxLayout(orientation)
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(4)
        self.portrait, self.landscape = QPushButton(tr("Retrato")), QPushButton(tr("Paisagem"))
        for button, portrait in ((self.portrait, True), (self.landscape, False)):
            button.setObjectName("segment")
            button.setCheckable(True)
            button.clicked.connect(lambda checked=False, p=portrait: self._set_orientation(p))
            row.addWidget(button)
        holder = QWidget()
        holder_row = QHBoxLayout(holder)
        holder_row.setContentsMargins(2, 2, 2, 2)
        holder_row.addWidget(orientation)
        holder.setObjectName("segmented")
        self._field(grid, 2, 1, "Orientação", holder)
        self.ppi_field = QSpinBox()
        self.ppi_field.setRange(*PPI_RANGE)
        self.ppi_field.setSuffix(" ppi")
        self.ppi_field.setKeyboardTracking(False)
        self.ppi_field.valueChanged.connect(self._ppi_changed)
        self._field(grid, 3, 0, "Resolução", self.ppi_field)
        mode = QLabel(tr("RGB · 8 bits"))
        mode.setObjectName("readonlyField")
        mode.setToolTip(tr("O OpenPix Studio edita em RGB de 8 bits por canal."))
        self._field(grid, 3, 1, "Modo de cor", mode)
        grid.addWidget(self._background_picker(), 4, 0, 1, 2)
        grid.setRowStretch(5, 1)
        return panel

    def _background_picker(self):
        box = QWidget()
        column = QVBoxLayout(box)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(6)
        column.addWidget(self._label(tr("Fundo")))
        row = QHBoxLayout()
        row.setSpacing(4)
        self.backgrounds = (
            ("Branco", (255, 255, 255, 255)),
            ("Preto", (0, 0, 0, 255)),
            ("Transparente", None),
            ("Cor de fundo", self.background_color + (255,)),
        )
        self.background_group = QButtonGroup(self)
        self.background_group.setExclusive(True)
        for index, (label, fill) in enumerate(self.backgrounds):
            button = QPushButton()
            button.setObjectName("swatch")
            button.setCheckable(True)
            button.setFixedSize(34, 28)
            button.setIconSize(QSize(26, 20))
            button.setToolTip(label)
            button.setAccessibleName(tr("Fundo: {cor}").format(cor=label))
            self.background_group.addButton(button, index)
            row.addWidget(button)
        self.background_label = QLabel()
        row.addSpacing(6)
        row.addWidget(self.background_label)
        row.addStretch(1)
        column.addLayout(row)
        self.background_group.idToggled.connect(self._background_changed)
        self.background_group.button(0).setChecked(True)
        self._paint_swatches()
        return box

    def _paint_swatches(self):
        ratio = self.devicePixelRatioF() or 1.0
        for index, (_, fill) in enumerate(self.backgrounds):
            self.background_group.button(index).setIcon(swatch_pixmap(fill, self.light, ratio=ratio))

    def _footer(self):
        footer = QWidget()
        footer.setObjectName("dialogFooter")
        row = QHBoxLayout(footer)
        row.setContentsMargins(16, 12, 16, 12)
        row.addStretch(1)
        cancel = QPushButton(tr("Cancelar"))
        cancel.clicked.connect(self.reject)
        self.create = QPushButton(tr("Criar"))
        self.create.setObjectName("primary")
        self.create.setDefault(True)
        self.create.clicked.connect(self.accept)
        row.addWidget(cancel)
        row.addWidget(self.create)
        return footer

    # ---- predefinições ----

    def presets_for(self, category):
        if category != "Recentes":
            return PRESET_CATEGORIES[category]
        recent = [(known_name(w, h, p), w, h, p) for w, h, p in self.recent]
        seen = {(w, h, p) for _, w, h, p in recent}
        recent += [item for item in DEFAULT_RECENT if item[1:] not in seen]
        return tuple(recent[:RECENT_LIMIT])

    def show_category(self, category):
        self.category = category
        self.category_buttons[category].setChecked(True)
        for card in self.cards:
            self.card_group.removeButton(card)
            card.deleteLater()
        self.cards = []
        for preset in self.presets_for(category):
            card = PresetCard(*preset, self.light)
            card.clicked.connect(lambda checked=False, c=card: self.pick(c))
            self.card_group.addButton(card)
            self.cards.append(card)
        self._reflow()
        self._mark_matching_card()

    def _reflow(self):
        while self.grid.count():
            self.grid.takeAt(0)
        available = max(CARD_MIN_WIDTH, self.scroll.viewport().width() - 40)
        columns = max(1, (available + 10) // (CARD_MIN_WIDTH + 10))
        for index, card in enumerate(self.cards):
            self.grid.addWidget(card, index // columns, index % columns)
        for column in range(columns):
            self.grid.setColumnStretch(column, 1)

    def resizeEvent(self, event):
        super().resizeEvent(event)
        if hasattr(self, "cards"):
            self._reflow()

    def showEvent(self, event):
        super().showEvent(event)
        self._reflow()  # a largura real da área só existe depois de mostrar

    def pick(self, card):
        _, width, height, ppi = card.preset
        self.width_px, self.height_px, self.ppi = width, height, ppi
        self._sync_fields()

    def _mark_matching_card(self):
        current = (self.width_px, self.height_px, self.ppi)
        for card in self.cards:
            card.setChecked(card.preset[1:] == current)

    # ---- campos ----

    def _to_px(self, value):
        per_inch = UNITS[self.unit][2]
        return round(value if per_inch is None else value / per_inch * self.ppi)

    def _from_px(self, pixels):
        per_inch = UNITS[self.unit][2]
        return pixels if per_inch is None else pixels / self.ppi * per_inch

    def _sync_fields(self):
        self._syncing = True
        try:
            _, suffix, _, decimals = UNITS[self.unit]
            for spin, pixels in ((self.width_field, self.width_px), (self.height_field, self.height_px)):
                spin.setDecimals(decimals)
                spin.setSuffix(" " + suffix)
                spin.setRange(self._from_px(1), self._from_px(MAX_DIMENSION))
                spin.setSingleStep(1 if decimals == 0 else 10 ** -max(0, decimals - 1))
                spin.setValue(self._from_px(pixels))
            self.ppi_field.setValue(self.ppi)
            portrait = self.height_px > self.width_px
            self.portrait.setChecked(portrait)
            self.landscape.setChecked(not portrait)
            self._mark_matching_card()
            self.create.setToolTip(f"{self.width_px} × {self.height_px} px · {self.ppi} ppi")
        finally:
            self._syncing = False

    def _size_edited(self):
        if self._syncing:
            return
        self.width_px = max(1, min(MAX_DIMENSION, self._to_px(self.width_field.value())))
        self.height_px = max(1, min(MAX_DIMENSION, self._to_px(self.height_field.value())))
        self._sync_fields()

    def _unit_changed(self, index):
        self.unit = index
        self._sync_fields()

    def _ppi_changed(self, value):
        if self._syncing:
            return
        if UNITS[self.unit][2] is not None:  # em cm, mm ou pol o tamanho físico se mantém
            inches_w, inches_h = self.width_px / self.ppi, self.height_px / self.ppi
            self.width_px = max(1, min(MAX_DIMENSION, round(inches_w * value)))
            self.height_px = max(1, min(MAX_DIMENSION, round(inches_h * value)))
        self.ppi = value
        self._sync_fields()

    def _set_orientation(self, portrait):
        if (self.height_px > self.width_px) != portrait and self.width_px != self.height_px:
            self.width_px, self.height_px = self.height_px, self.width_px
        self._sync_fields()

    def _background_changed(self, index, checked):
        if checked:
            self.background_label.setText(self.backgrounds[index][0])

    # ---- resultado ----

    def spec(self):
        index = max(0, self.background_group.checkedId())
        fill = self.backgrounds[index][1]
        return {
            "width": self.width_px,
            "height": self.height_px,
            "ppi": self.ppi,
            "name": self.name.text().strip(),
            "background": (255, 255, 255, 0) if fill is None else fill,
        }


def new_document_dialog(parent, *, width=1920, height=1080, ppi=72, recent=(), background=(255, 255, 255),
                        light=False):
    """Mostra o diálogo; devolve spec() ao criar ou None ao cancelar."""
    dialog = NewDocumentDialog(parent, width=width, height=height, ppi=ppi, recent=recent, background=background,
                               light=light)
    return dialog.spec() if dialog.exec() else None


def size_dialog(parent, title, w=1920, h=1080, new=False):
    """Tamanho da imagem ou da tela (e o antigo novo documento simples)."""
    d = QDialog(parent)
    d.setWindowTitle(title)
    d.setMinimumWidth(360)
    layout = QVBoxLayout(d)
    layout.setContentsMargins(18, 18, 18, 14)
    layout.setSpacing(14)
    form = QFormLayout()
    form.setVerticalSpacing(10)
    widths = []
    for label, value in [("Largura", w), ("Altura", h)]:
        spin = QSpinBox()
        spin.setRange(1, MAX_DIMENSION)
        spin.setValue(value)
        spin.setSuffix(" px")
        widths.append(spin)
        form.addRow(label, spin)
    transparent = QCheckBox(tr("Fundo transparente"))
    if new:
        form.addRow("", transparent)
    layout.addLayout(form)
    buttons = QDialogButtonBox(
        QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel
    )
    ok = buttons.button(QDialogButtonBox.StandardButton.Ok)
    ok.setText(tr("Criar") if new else tr("Aplicar"))
    ok.setObjectName("primary")
    buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
    buttons.accepted.connect(d.accept)
    buttons.rejected.connect(d.reject)
    layout.addWidget(buttons)
    if d.exec():
        return widths[0].value(), widths[1].value(), transparent.isChecked()
