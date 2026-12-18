"""Estilo de camada (especificacao/23): lista de efeitos, uma página por efeito e prévia no motor.

O diálogo edita uma cópia do estilo no formato de `ui.native` (dicionário com
`fill_opacity`, `blend_if` e `effects`). A cada mudança chama `on_change(estilo)`,
juntando as que chegarem em 30 ms; quem abre decide o que é prévia e o que é gravar.
"""

import copy

from PySide6.QtCore import Qt, QTimer
from PySide6.QtWidgets import (
    QCheckBox, QComboBox, QDialog, QGridLayout, QHBoxLayout, QLabel, QListWidget, QListWidgetItem,
    QPushButton, QSpinBox, QStackedWidget, QVBoxLayout, QWidget,
)

from ui.translations import tr
from ui.components.effect_controls import ColorControl, NumberControl
from ui.native import GRADIENT_KINDS, STYLE_KINDS

LABELS = {
    "drop_shadow": "Sombra projetada",
    "inner_shadow": "Sombra interna",
    "outer_glow": "Brilho externo",
    "inner_glow": "Brilho interno",
    "bevel": "Chanfro e relevo",
    "satin": "Cetim",
    "color_overlay": "Sobreposição de cor",
    "gradient_overlay": "Sobreposição de degradê",
    "stroke": "Traçado",
}
HEAD = "Opções de mesclagem"

# Ordem da lista: o que fica por baixo do corpo primeiro, como o desenho é feito.
ORDER = ("drop_shadow", "outer_glow", "bevel", "stroke", "inner_shadow", "inner_glow", "satin",
         "color_overlay", "gradient_overlay")

_BLEND, _COLOR, _OPACITY = ("blend", "Modo"), ("color", "Cor"), ("opacity", "Opacidade")
FIELDS = {
    "drop_shadow": [_BLEND, _COLOR, _OPACITY, ("angle", "Ângulo"), ("distance", "Distância"),
                    ("spread", "Espalhar"), ("size", "Tamanho")],
    "inner_shadow": [_BLEND, _COLOR, _OPACITY, ("angle", "Ângulo"), ("distance", "Distância"),
                     ("spread", "Contrair"), ("size", "Tamanho")],
    "outer_glow": [_BLEND, _COLOR, _OPACITY, ("spread", "Espalhar"), ("size", "Tamanho")],
    "inner_glow": [_BLEND, _COLOR, _OPACITY, ("variant", "Origem", ("Borda", "Centro")),
                   ("spread", "Contrair"), ("size", "Tamanho")],
    "bevel": [("variant", "Estilo", ("Interno", "Externo", "Relevo", "Almofada")), ("depth", "Profundidade"),
              ("invert", "Para baixo"), ("size", "Tamanho"), ("soften", "Suavizar"), ("angle", "Ângulo"),
              ("altitude", "Altitude"), ("blend", "Modo da luz"), ("color", "Cor da luz"),
              ("opacity", "Opacidade da luz"), ("blend2", "Modo da sombra"), ("color2", "Cor da sombra"),
              ("opacity2", "Opacidade da sombra")],
    "satin": [_BLEND, _COLOR, _OPACITY, ("angle", "Ângulo"), ("distance", "Distância"), ("size", "Tamanho"),
              ("invert", "Inverter")],
    "color_overlay": [_BLEND, _COLOR, _OPACITY],
    "gradient_overlay": [_BLEND, _OPACITY, ("color", "Cor inicial"), ("color2", "Cor final"),
                         ("invert", "Reverter"), ("variant", "Estilo", GRADIENT_KINDS), ("angle", "Ângulo"),
                         ("size", "Escala")],
    "stroke": [("size", "Tamanho"), ("variant", "Posição", ("Fora", "Dentro", "Centro")), _BLEND, _OPACITY,
               _COLOR],
}
HINTS = {
    "bevel": "Luz e sombra pela borda da forma; Externo e Relevo desenham também fora dela.",
    "gradient_overlay": "Alinhado ao conteúdo da camada; num grupo, ao documento.",
    "stroke": "Fora do contorno, dentro dele ou metade de cada lado.",
}


def _number(kind, field):
    """(descrição do controle numérico, fator entre o motor e o que se mostra)."""
    percent = {"type": "int", "min": 0, "max": 100, "step": 1, "unit": "%"}
    if field in ("opacity", "opacity2", "spread"):
        return percent, 100.0
    if field == "depth":
        return dict(percent, min=1, max=1000), 100.0
    if field == "angle":
        return {"type": "angle", "min": -180, "max": 180, "step": 1, "unit": "°"}, 1.0
    if field == "altitude":
        return {"type": "angle", "min": 0, "max": 90, "step": 1, "unit": "°"}, 1.0
    if field == "size" and kind == "gradient_overlay":
        return dict(percent, min=10, max=150), 1.0
    high = {"distance": 1000, "soften": 16}.get(field, 250)
    return {"type": "int", "min": 0, "max": high, "step": 1, "unit": "px"}, 1.0


def _wrap_angle(value):
    return ((float(value) + 180.0) % 360.0) - 180.0


def _rgb_int(rgb):
    r, g, b = (int(c) for c in rgb[:3])
    return (r << 16) | (g << 8) | b


def _int_rgb(value):
    value = int(value)
    return [(value >> 16) & 255, (value >> 8) & 255, value & 255]


class LayerStyleDialog(QDialog):
    """Edita `style` (cópia). `defaults` traz os valores iniciais de cada efeito; `blends`, os nomes dos modos."""

    def __init__(self, parent, style, defaults, blends, *, on_change=None, start=None, layer_name=""):
        super().__init__(parent)
        self._style = copy.deepcopy(style)
        self._defaults = defaults
        self._blends = list(blends)
        self._on_change = on_change
        self._setters = {}  # (efeito ou None, campo) → função que mostra o valor do motor
        self.setWindowTitle(tr("Estilo de camada — {nome}").format(nome=layer_name) if layer_name
                            else tr("Estilo de camada"))
        self.setMinimumSize(920, 560)

        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.setInterval(30)
        self._timer.timeout.connect(self.flush)

        outer = QHBoxLayout(self)
        outer.setContentsMargins(18, 16, 18, 16)
        outer.setSpacing(16)

        self.effects = QListWidget()
        self.effects.setObjectName("styleEffects")
        self.effects.setFixedWidth(210)
        self.effects.setAccessibleName(tr("Efeitos"))
        head = QListWidgetItem(HEAD)
        head.setData(Qt.ItemDataRole.UserRole, None)
        self.effects.addItem(head)
        for kind in ORDER:
            item = QListWidgetItem(tr(LABELS[kind]))
            item.setData(Qt.ItemDataRole.UserRole, kind)
            item.setFlags(item.flags() | Qt.ItemFlag.ItemIsUserCheckable)
            item.setCheckState(self._check_state(kind))
            self.effects.addItem(item)
        outer.addWidget(self.effects)

        self.pages = QStackedWidget()
        self.pages.addWidget(self._head_page())
        for kind in ORDER:
            self.pages.addWidget(self._effect_page(kind))
        outer.addWidget(self.pages, 1)

        actions = QVBoxLayout()
        actions.setSpacing(6)
        ok = QPushButton(tr("OK"))
        ok.setObjectName("primary")
        ok.setDefault(True)
        ok.clicked.connect(self.accept)
        cancel = QPushButton(tr("Cancelar"))
        cancel.clicked.connect(self.reject)
        self.reset_button = QPushButton(tr("Padrões do efeito"))
        self.reset_button.setToolTip(tr("Volta o efeito mostrado aos valores iniciais"))
        self.reset_button.clicked.connect(self.reset_current)
        self.clear_button = QPushButton(tr("Desligar todos"))
        self.clear_button.setToolTip(tr("Desliga os efeitos; as opções de mesclagem voltam ao neutro"))
        self.clear_button.clicked.connect(self.clear_all)
        for button in (ok, cancel):
            button.setMinimumWidth(130)
            actions.addWidget(button)
        actions.addSpacing(10)
        actions.addWidget(self.reset_button)
        actions.addWidget(self.clear_button)
        actions.addStretch(1)
        outer.addLayout(actions)

        self.effects.currentRowChanged.connect(self.pages.setCurrentIndex)
        self.effects.currentRowChanged.connect(lambda row: self.reset_button.setEnabled(row > 0))
        self.effects.itemChanged.connect(self._item_toggled)
        self.select(start)

    # ---- estado ----

    def style(self):
        """Cópia do estilo editado, no formato de ui.native."""
        return copy.deepcopy(self._style)

    def select(self, kind):
        """Mostra a página do efeito (None: opções de mesclagem)."""
        row = 0 if kind is None else 1 + ORDER.index(kind)
        self.effects.setCurrentRow(row)
        self.reset_button.setEnabled(row > 0)

    def set_value(self, kind, field, value):
        """Muda um valor no formato do motor (testes e automação) e atualiza o controle."""
        if kind is None and field.startswith("blend_if"):  # "blend_if<faixa><coluna>", como os controles
            self._blend_if(int(field[-2]), int(field[-1]), value)
            self._show(kind, field)
            return
        target = self._style if kind is None else self._style["effects"][kind]
        target[field] = value
        self._show(kind, field)
        if kind is not None and field != "enabled":
            self._enable(kind)
        self._changed()

    def flush(self):
        """Manda a mudança pendente agora."""
        if self._timer.isActive():
            self._timer.stop()
        if self._on_change:
            self._on_change(self.style())

    def reset_current(self):
        kind = self.effects.currentItem().data(Qt.ItemDataRole.UserRole) if self.effects.currentItem() else None
        if kind is None:
            return
        enabled = self._style["effects"][kind]["enabled"]
        self._style["effects"][kind] = copy.deepcopy(self._defaults["effects"][kind])
        self._style["effects"][kind]["enabled"] = enabled
        for field, *_ in FIELDS[kind]:
            self._show(kind, field)
        self._changed()

    def clear_all(self):
        for kind in STYLE_KINDS:
            self._style["effects"][kind]["enabled"] = False
        self._style["fill_opacity"] = 1.0
        self._style["blend_if"] = [[0, 0, 255, 255], [0, 0, 255, 255]]
        self._show(None, "fill_opacity")
        for row in range(2):
            for column in range(4):
                self._show(None, f"blend_if{row}{column}")
        self._sync_checks()
        self._changed()

    # ---- páginas ----

    def _page(self, title, hint=None):
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(12)
        heading = QLabel(title)
        heading.setObjectName("sectionTitle")
        layout.addWidget(heading)
        if hint:
            note = QLabel(hint)
            note.setObjectName("settingHelp")
            note.setWordWrap(True)
            layout.addWidget(note)
        grid = QGridLayout()
        grid.setHorizontalSpacing(12)
        grid.setVerticalSpacing(10)
        grid.setColumnStretch(1, 1)
        layout.addLayout(grid)
        layout.addStretch(1)
        return page, grid

    def _row(self, grid, label, control):
        row = grid.rowCount()
        text = QLabel(label)
        text.setBuddy(control)
        text.setMaximumWidth(160)
        grid.addWidget(text, row, 0)
        grid.addWidget(control, row, 1)

    def _head_page(self):
        page, grid = self._page(HEAD, "Opacidade do preenchimento vale só para os pixels da camada; os efeitos "
                                      "continuam inteiros. Mesclar por luminosidade esconde os pixels desta camada "
                                      "ou da de baixo fora das faixas, com transição entre os dois números.")
        fill = NumberControl({"type": "int", "min": 0, "max": 100, "step": 1, "unit": "%"},
                             round(self._style["fill_opacity"] * 100))
        fill.changed.connect(lambda value: self._edit(None, "fill_opacity", value / 100.0))
        self._setters[(None, "fill_opacity")] = lambda: fill.set_value(round(self._style["fill_opacity"] * 100))
        self._row(grid, tr("Opacidade do preenchimento"), fill)
        ranges = QGridLayout()  # Mesclar por luminosidade: uma linha por camada, preto e branco em colunas
        ranges.setHorizontalSpacing(6)
        ranges.setVerticalSpacing(8)
        for column, caption in enumerate((tr("Preto de"), tr("até"), tr("Branco de"), tr("até"))):
            header = QLabel(caption)
            header.setObjectName("settingHelp")
            ranges.addWidget(header, 0, column + 1)
        for row, label in enumerate((tr("Esta camada"), tr("Camada de baixo"))):
            ranges.addWidget(QLabel(label), row + 1, 0)
            for column in range(4):
                spin = QSpinBox()
                spin.setRange(0, 255)
                spin.setFixedWidth(72)
                spin.setAccessibleName(f"{label}: {'preto' if column < 2 else 'branco'} {column % 2 + 1}")
                spin.setValue(int(self._style["blend_if"][row][column]))
                spin.valueChanged.connect(lambda value, r=row, c=column: self._blend_if(r, c, value))
                self._setters[(None, f"blend_if{row}{column}")] = (
                    lambda s=spin, r=row, c=column: self._quiet(s, int(self._style["blend_if"][r][c])))
                ranges.addWidget(spin, row + 1, column + 1)
        ranges.setColumnStretch(5, 1)
        heading = QLabel(tr("Mesclar por luminosidade"))
        heading.setObjectName("sectionTitle")
        grid.addWidget(heading, grid.rowCount(), 0, 1, 2)
        grid.addLayout(ranges, grid.rowCount(), 0, 1, 2)
        return page

    def _effect_page(self, kind):
        hint = HINTS.get(kind)
        page, grid = self._page(tr(LABELS[kind]), tr(hint) if hint else hint)
        fx = self._style["effects"][kind]
        for field, label, *extra in FIELDS[kind]:
            if field in ("blend", "blend2"):
                control = QComboBox()
                control.addItems([tr(name) for name in self._blends])
                control.setCurrentIndex(int(fx[field]))
                control.currentIndexChanged.connect(lambda v, f=field: self._edit(kind, f, int(v)))
                self._setters[(kind, field)] = lambda c=control, f=field: self._quiet(
                    c, int(self._style["effects"][kind][f]))
            elif field in ("color", "color2"):
                control = ColorControl(_rgb_int(fx[field]))
                control.changed.connect(lambda v, f=field: self._edit(kind, f, _int_rgb(v)))
                self._setters[(kind, field)] = lambda c=control, f=field: c.set_value(
                    _rgb_int(self._style["effects"][kind][f]))
            elif field == "variant":
                control = QComboBox()
                control.addItems([tr(name) for name in extra[0]])
                control.setCurrentIndex(int(fx[field]))
                control.currentIndexChanged.connect(lambda v: self._edit(kind, "variant", int(v)))
                self._setters[(kind, field)] = lambda c=control: self._quiet(
                    c, int(self._style["effects"][kind]["variant"]))
            elif field == "invert":
                control = QCheckBox()
                control.setChecked(bool(fx[field]))
                control.toggled.connect(lambda v: self._edit(kind, "invert", bool(v)))
                self._setters[(kind, field)] = lambda c=control: self._quiet(
                    c, bool(self._style["effects"][kind]["invert"]))
            else:
                spec, scale = _number(kind, field)
                shown = _wrap_angle(fx[field]) if field == "angle" else fx[field] * scale
                control = NumberControl(spec, round(shown))
                control.changed.connect(lambda v, f=field, k=scale: self._edit(kind, f, v / k))
                self._setters[(kind, field)] = lambda c=control, f=field, k=scale: c.set_value(round(
                    _wrap_angle(self._style["effects"][kind][f]) if f == "angle"
                    else self._style["effects"][kind][f] * k))
            control.setAccessibleName(f"{tr(LABELS[kind])}: {tr(label)}")
            self._row(grid, label, control)
        return page

    # ---- mudanças ----

    @staticmethod
    def _quiet(control, value):
        control.blockSignals(True)
        if isinstance(control, QCheckBox):
            control.setChecked(value)
        elif isinstance(control, QComboBox):
            control.setCurrentIndex(value)
        else:
            control.setValue(value)
        control.blockSignals(False)

    def _show(self, kind, field):
        setter = self._setters.get((kind, field))
        if setter:
            setter()

    def _check_state(self, kind):
        return Qt.CheckState.Checked if self._style["effects"][kind]["enabled"] else Qt.CheckState.Unchecked

    def _sync_checks(self):
        self.effects.blockSignals(True)
        for row in range(1, self.effects.count()):
            item = self.effects.item(row)
            item.setCheckState(self._check_state(item.data(Qt.ItemDataRole.UserRole)))
        self.effects.blockSignals(False)

    def _enable(self, kind):
        if not self._style["effects"][kind]["enabled"]:
            self._style["effects"][kind]["enabled"] = True
            self._sync_checks()

    def _edit(self, kind, field, value):
        if kind is None:
            self._style[field] = value
        else:
            self._style["effects"][kind][field] = value
            self._enable(kind)  # mexer num efeito desligado liga ele
        self._changed()

    def _blend_if(self, row, column, value):
        values = self._style["blend_if"][row]
        values[column] = int(value)
        pair = column - column % 2  # 0,1 = preto; 2,3 = branco: o primeiro não passa do segundo
        if values[pair] > values[pair + 1]:
            other = pair + 1 if column == pair else pair
            values[other] = values[column]
            self._show(None, f"blend_if{row}{other}")
        self._changed()

    def _item_toggled(self, item):
        kind = item.data(Qt.ItemDataRole.UserRole)
        if kind is None:
            return
        self._style["effects"][kind]["enabled"] = item.checkState() == Qt.CheckState.Checked
        self._changed()

    def _changed(self):
        if self._on_change and not self._timer.isActive():
            self._timer.start()
