"""Painel de amostras: faixas compactas de cores agrupadas, com grupos recolhíveis.

Clique define a cor da frente; Alt+clique, a de fundo. "Minhas cores" guarda
as cores que o usuário acrescenta com o botão +; clique direito remove.
Arquivos .aco/.ase carregados viram grupos próprios (clique direito no título
remove o grupo); quem lê e grava os arquivos é o coordenador, pelo motor.
O painel inteiro é desenhado num só widget (QPainter), sem um botão por cor.
"""

from PySide6.QtCore import QRectF, QSize, Qt, Signal
from PySide6.QtGui import QColor, QPainter, QPainterPath, QPen
from PySide6.QtWidgets import (
    QHBoxLayout,
    QMenu,
    QScrollArea,
    QSizePolicy,
    QToolTip,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.components.common import tool_button
from ui.themes import tokens

# Paletas próprias: dez cores por faixa, da mais escura para a mais clara.
PALETTES = (
    ("Neutros", ["#000000", "#1c1c1c", "#383838", "#555555", "#717171",
                 "#8e8e8e", "#aaaaaa", "#c6c6c6", "#e3e3e3", "#ffffff"]),
    ("Vivas", ["#e53935", "#fb8c00", "#fdd835", "#7cb342", "#43a047",
               "#00897b", "#00acc1", "#1e88e5", "#5e35b1", "#d81b60"]),
    ("Suaves", ["#f4a6a6", "#f7c59f", "#f6e7a1", "#cde8a5", "#a8e0c0",
                "#a3dcdc", "#a7c7f2", "#b9b2ef", "#dcb3ec", "#f2b3d4"]),
    ("Terrosas", ["#3e2723", "#5d4037", "#795548", "#8d6e63", "#a1887f",
                  "#c19a6b", "#d7b48e", "#e8cfae", "#f3e3cf", "#fbf4ea"]),
)
CUSTOM = "Minhas cores"
HEADER = 24      # altura do cabeçalho de grupo
STRIP = 22       # altura de uma faixa de cores
PER_ROW = 10     # cores por faixa
GAP = 8          # espaço depois de cada grupo
SIDE = 10        # margem lateral


class SwatchGrid(QWidget):
    colorPicked = Signal(int, QColor)  # 0 = frente, 1 = fundo
    customChanged = Signal(list)
    groupsChanged = Signal(list)  # grupos carregados: [{"name", "colors", "names"}]

    def __init__(self, light=False, parent=None):
        super().__init__(parent)
        self.light = light
        self.custom = []
        self.loaded = []  # (nome, cores "#rrggbb", nomes das amostras)
        self.collapsed = set()
        self.hover = None  # (grupo, índice)
        self.current = None  # cor da frente atual, marcada na faixa
        self.setMouseTracking(True)
        self.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Fixed)

    # ---- dados ----

    def groups(self):
        return list(PALETTES) + [(name, colors) for name, colors, _ in self.loaded] + [(CUSTOM, self.custom)]

    def add_group(self, name, colors, names=None):
        """Grupo vindo de um arquivo; o nome ganha um número se já existir. Devolve o nome usado."""
        taken = {group for group, _ in self.groups()}
        base, number = (name or "Amostras").strip() or "Amostras", 2
        unique = base
        while unique in taken:
            unique, number = f"{base} {number}", number + 1
        colors = [QColor(c).name() for c in colors]
        names = list(names or [""] * len(colors))[:len(colors)]
        names += [""] * (len(colors) - len(names))
        self.loaded.append((unique, colors, names))
        self.collapsed.discard(unique)
        self.updateGeometry()
        self.update()
        self.groupsChanged.emit(self.loaded_groups())
        return unique

    def remove_group(self, name):
        self.loaded = [entry for entry in self.loaded if entry[0] != name]
        self.updateGeometry()
        self.update()
        self.groupsChanged.emit(self.loaded_groups())

    def loaded_groups(self):
        return [{"name": name, "colors": list(colors), "names": list(names)} for name, colors, names in self.loaded]

    def set_loaded(self, groups):
        """Restaura grupos guardados (ignora entradas malformadas)."""
        self.loaded = []
        for group in groups or []:
            if isinstance(group, dict) and isinstance(group.get("colors"), list):
                colors = [QColor(c).name() for c in group["colors"] if QColor(c).isValid()]
                names = [str(n) for n in group.get("names", [])][:len(colors)]
                self.loaded.append((str(group.get("name", "Amostras")), colors, names + [""] * (len(colors) - len(names))))
        self.updateGeometry()
        self.update()

    def swatch_name(self, group, index):
        for name, _, names in self.loaded:
            if name == group:
                return names[index]
        return ""

    def set_custom(self, colors):
        self.custom = [QColor(c).name() for c in colors if QColor(c).isValid()][:40]
        self.updateGeometry()
        self.update()

    def add_custom(self, color):
        name = QColor(color).name()
        if name in self.custom:
            return
        self.custom.append(name)
        self.collapsed.discard(CUSTOM)
        self.updateGeometry()
        self.update()
        self.customChanged.emit(list(self.custom))

    def remove_custom(self, index):
        del self.custom[index]
        self.updateGeometry()
        self.update()
        self.customChanged.emit(list(self.custom))

    # ---- geometria ----

    def _layout(self):
        """Lista de (tipo, grupo, índice, retângulo) — cabeçalhos e amostras."""
        items, y = [], 6
        width = max(40, self.width() - 2 * SIDE)
        for name, colors in self.groups():
            items.append(("header", name, -1, QRectF(SIDE, y, width, HEADER)))
            y += HEADER
            if name not in self.collapsed:
                if not colors:
                    items.append(("empty", name, -1, QRectF(SIDE, y, width, STRIP)))
                    y += STRIP
                for start in range(0, len(colors), PER_ROW):
                    for k in range(min(PER_ROW, len(colors) - start)):
                        x0 = SIDE + round(width * k / PER_ROW)
                        x1 = SIDE + round(width * (k + 1) / PER_ROW)
                        items.append(("swatch", name, start + k, QRectF(x0, y, x1 - x0, STRIP)))
                    y += STRIP
            y += GAP
        return items, y

    def sizeHint(self):
        return QSize(240, self._layout()[1])

    def minimumSizeHint(self):
        return QSize(160, self._layout()[1])

    def hasHeightForWidth(self):
        return True

    def heightForWidth(self, width):
        return self._layout()[1]

    def _hit(self, pos):
        for kind, group, index, rect in self._layout()[0]:
            if rect.contains(pos):
                return kind, group, index
        return None, None, -1

    def _color(self, group, index):
        return dict(self.groups())[group][index]

    # ---- desenho ----

    def paintEvent(self, event):
        t = tokens(self.light)
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        items, _ = self._layout()
        strips = {}
        for kind, group, index, rect in items:
            if kind == "header":
                self._paint_header(p, t, group, rect)
            elif kind == "empty":
                p.setPen(QColor(t.muted))
                p.drawText(rect.adjusted(2, 0, 0, 0), Qt.AlignmentFlag.AlignVCenter, tr("Use + para guardar a cor da frente"))
            else:
                p.fillRect(rect, QColor(self._color(group, index)))
                key = (group, rect.top())  # uma faixa = amostras do mesmo grupo na mesma linha
                strips[key] = strips[key].united(rect) if key in strips else QRectF(rect)
        # contorno arredondado de cada faixa, por cima das cores
        p.setBrush(Qt.BrushStyle.NoBrush)
        p.setPen(QPen(QColor(t.border), 1))
        for rect in strips.values():
            outline = QPainterPath()
            outline.addRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3)
            frame = QPainterPath()
            frame.addRect(rect.adjusted(-2, -2, 2, 2))
            p.fillPath(frame.subtracted(outline), QColor(t.panel))  # cantos arredondados
            p.drawPath(outline)
        for kind, group, index, rect in items:
            if kind != "swatch":
                continue
            color = QColor(self._color(group, index))
            if self.current is not None and color.rgb() == self.current.rgb():
                self._mark(p, rect, color)
            if self.hover == (group, index):
                p.setPen(QPen(QColor("#ffffff"), 1.5))
                p.drawRect(rect.adjusted(1, 1, -1, -1))
                p.setPen(QPen(QColor("#000000"), 1))
                p.drawRect(rect.adjusted(0.5, 0.5, -0.5, -0.5))

    def _paint_header(self, p, t, group, rect):
        collapsed = group in self.collapsed
        p.setPen(QPen(QColor(t.muted), 1.4))
        cx, cy = rect.left() + 6, rect.center().y()
        chevron = QPainterPath()
        if collapsed:  # ›
            chevron.moveTo(cx - 2, cy - 4)
            chevron.lineTo(cx + 2, cy)
            chevron.lineTo(cx - 2, cy + 4)
        else:  # ⌄
            chevron.moveTo(cx - 4, cy - 2)
            chevron.lineTo(cx, cy + 2)
            chevron.lineTo(cx + 4, cy - 2)
        p.drawPath(chevron)
        p.setPen(QColor(t.text))
        # Os de fábrica e Minhas cores são chave; um grupo vindo de arquivo tem o
        # nome que o arquivo traz e volta intacto de tr().
        p.drawText(rect.adjusted(18, 0, 0, 0), Qt.AlignmentFlag.AlignVCenter, tr(group))

    @staticmethod
    def _mark(p, rect, color):
        """Pontinho na amostra igual à cor da frente atual."""
        dot = QColor("#000000" if color.lightnessF() > 0.55 else "#ffffff")
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(dot)
        p.drawEllipse(rect.center(), 2.5, 2.5)
        p.setBrush(Qt.BrushStyle.NoBrush)

    # ---- interação ----

    def mouseMoveEvent(self, event):
        kind, group, index = self._hit(event.position())
        hover = (group, index) if kind == "swatch" else None
        if hover != self.hover:
            self.hover = hover
            self.update()
        self.setCursor(Qt.CursorShape.PointingHandCursor if kind in ("swatch", "header") else Qt.CursorShape.ArrowCursor)
        if hover:
            color = QColor(self._color(group, index))
            label = self.swatch_name(group, index)
            QToolTip.showText(
                event.globalPosition().toPoint(),
                (f"{label}  ·  " if label else "") + f"{color.name().upper()}  ·  clique: frente  ·  Alt+clique: fundo",
                self,
            )

    def leaveEvent(self, event):
        self.hover = None
        self.update()

    def mousePressEvent(self, event):
        kind, group, index = self._hit(event.position())
        if kind == "header" and event.button() == Qt.MouseButton.RightButton and any(
                name == group for name, _, _ in self.loaded):
            menu = QMenu(self)
            remove = menu.addAction(tr("Remover o grupo “{nome}”").format(nome=tr(group)))
            if menu.exec(event.globalPosition().toPoint()) is remove:
                self.remove_group(group)
        elif kind == "header" and event.button() == Qt.MouseButton.LeftButton:
            self.collapsed ^= {group}
            self.updateGeometry()
            self.update()
        elif kind == "swatch" and event.button() == Qt.MouseButton.LeftButton:
            target = 1 if event.modifiers() & Qt.KeyboardModifier.AltModifier else 0
            self.colorPicked.emit(target, QColor(self._color(group, index)))
        elif kind == "swatch" and group == CUSTOM and event.button() == Qt.MouseButton.RightButton:
            menu = QMenu(self)
            remove = menu.addAction(tr("Remover amostra"))
            if menu.exec(event.globalPosition().toPoint()) is remove:
                self.remove_custom(index)


class SwatchPanel(QWidget):
    """Grade rolável de amostras e, embaixo, o botão de guardar a cor da frente."""

    colorPicked = Signal(int, QColor)
    customChanged = Signal(list)
    groupsChanged = Signal(list)
    loadRequested = Signal()  # Carregar amostras (.aco/.ase)
    saveRequested = Signal()  # Salvar Minhas cores

    def __init__(self, light=False, parent=None):
        super().__init__(parent)
        self.foreground = QColor("black")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        self.grid = SwatchGrid(light)
        self.grid.colorPicked.connect(self.colorPicked.emit)
        self.grid.customChanged.connect(self.customChanged.emit)
        self.grid.groupsChanged.connect(self.groupsChanged.emit)
        scroll = QScrollArea()
        scroll.setObjectName("swatchScroll")
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        scroll.setWidget(self.grid)
        layout.addWidget(scroll, 1)
        footer = QWidget()
        footer.setObjectName("panelFooter")
        row = QHBoxLayout(footer)
        row.setContentsMargins(8, 2, 8, 2)
        self.load_button = tool_button("folder-open", tr("Carregar amostras (.aco, .ase)…"), self.loadRequested.emit,
                                       light=light)
        self.save_button = tool_button("arrow-down-to-line", tr("Salvar Minhas cores (.aco, .ase)…"),
                                       self.saveRequested.emit, light=light)
        row.addWidget(self.load_button)
        row.addWidget(self.save_button)
        row.addStretch(1)
        self.add_button = tool_button(
            "plus", tr("Guardar a cor da frente em Minhas cores"), lambda: self.grid.add_custom(self.foreground), light=light
        )
        row.addWidget(self.add_button)
        layout.addWidget(footer)

    def sync(self, foreground):
        self.foreground = QColor(*foreground)
        self.grid.current = self.foreground
        self.grid.update()

    def set_light(self, light):
        self.grid.light = light
        self.grid.update()
