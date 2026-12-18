"""Liquefazer (especificacao/25): janela própria com a camada ativa, o pincel e as opções.

O campo de deslocamento e a imagem deformada ficam no C (`Engine.liquify_*`). Aqui só se
apresenta a prévia, se traduz o mouse em segmentos de traço (coordenadas da prévia) e se lê
de volta a área que mudou. Quem abre a janela decide o que fazer com Aplicar/Cancelar.
"""

from PySide6.QtCore import QPointF, QRectF, Qt, QTimer, Signal
from PySide6.QtGui import QBrush, QColor, QImage, QKeySequence, QPainter, QPen, QPixmap, QShortcut
from PySide6.QtWidgets import (
    QButtonGroup,
    QDialog,
    QHBoxLayout,
    QLabel,
    QPushButton,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.components.common import tool_button
from ui.components.effect_controls import NumberControl
from ui.dialogs.basic_editing import _buttons
from ui.native import LIQUIFY_MAX_SIZE
from ui.style import checker_brush
from ui.themes import tokens

# (ferramenta do motor, ícone, rótulo, tecla)
TOOLS = (
    ("push", "liquify-push", "Empurrar", "W"),
    ("reconstruct", "liquify-reconstruct", "Reconstruir", "R"),
    ("twirl_cw", "liquify-twirl-cw", "Girar no sentido horário", "C"),
    ("twirl_ccw", "liquify-twirl-ccw", "Girar no sentido anti-horário", "Shift+C"),
    ("pucker", "liquify-pucker", "Contrair", "S"),
    ("bloat", "liquify-bloat", "Inflar", "B"),
)
# Alt durante o traço troca pelo oposto.
OPPOSITE = {"twirl_cw": "twirl_ccw", "twirl_ccw": "twirl_cw", "pucker": "bloat", "bloat": "pucker"}
DEFAULT_BRUSH = {"size": 100.0, "pressure": 50.0, "density": 50.0}  # px, %, %
FIELDS = (
    ("size", "Tamanho", 2, int(LIQUIFY_MAX_SIZE), "px", "Diâmetro do pincel ([ e ] mudam)"),
    ("pressure", "Pressão", 0, 100, "%", "Quanto cada toque deforma"),
    ("density", "Densidade", 0, 100, "%", "0: queda suave desde o centro; 100: força quase igual até a borda"),
)
REPEAT_MS = 50  # girar, contrair, inflar e reconstruir continuam com o botão parado
SIZE_STEP = 1.15  # [ e ]
ZOOM_LIMITS = (0.05, 32.0)


class LiquifyView(QWidget):
    """Prévia da camada deformada, com zoom (roda), arrasto da vista (espaço ou botão do
    meio) e o círculo do pincel. Um arrasto com o botão esquerdo manda segmentos ao motor."""

    stroked = Signal()  # a prévia mudou

    def __init__(self, engine, area, doc_size, *, light=False, parent=None):
        super().__init__(parent)
        self.engine = engine
        self.area = tuple(area)  # (x, y, largura, altura) da prévia no documento
        self.doc_size = tuple(doc_size)
        self.light = light
        self.tool = "push"
        self.brush = dict(DEFAULT_BRUSH)
        self.scale = 1.0
        self.offset = QPointF(0, 0)
        self.image = QImage()
        self._fitted = False
        self._last = None  # último ponto do traço, coordenadas da prévia
        self._mouse = None  # posição do mouse no widget (círculo do pincel)
        self._pan = None  # (posição do mouse, deslocamento) no início do arrasto da vista
        self._space = False
        self._alt = False
        self._repeat = QTimer(self)
        self._repeat.setInterval(REPEAT_MS)
        self._repeat.timeout.connect(self._repeat_dab)
        self.setMouseTracking(True)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.setCursor(Qt.CursorShape.CrossCursor)
        self.setMinimumSize(280, 220)
        self.setAccessibleName(tr("Prévia do Liquefazer"))
        self.reload()

    # ---- prévia ----

    def reload(self):
        """Lê a prévia inteira do motor (abertura e Reconstruir tudo)."""
        w, h = self.area[2], self.area[3]
        data = self.engine.liquify_read(0, 0, w, h)
        if data is None:
            self.image = QImage()
        else:
            self.image = QImage(data, w, h, w * 4, QImage.Format.Format_RGBA8888).copy()
        self.update()

    def apply(self, x0, y0, x1, y1):
        """Um segmento do traço (coordenadas da prévia); devolve True se a prévia mudou."""
        tool = OPPOSITE.get(self.tool, self.tool) if self._alt else self.tool
        brush = {
            "size": float(self.brush["size"]),
            "pressure": float(self.brush["pressure"]) / 100.0,
            "density": float(self.brush["density"]) / 100.0,
        }
        dirty = self.engine.liquify_stroke(tool, brush, x0, y0, x1, y1)
        if not dirty or self.image.isNull():
            return False
        x, y, w, h = dirty
        data = self.engine.liquify_read(x, y, w, h)
        if data is None:
            return False
        patch = QImage(data, w, h, w * 4, QImage.Format.Format_RGBA8888)
        p = QPainter(self.image)
        p.setCompositionMode(QPainter.CompositionMode.CompositionMode_Source)
        p.drawImage(x, y, patch)
        p.end()
        self.update(self._view_rect(x, y, w, h).toAlignedRect().adjusted(-2, -2, 2, 2))
        self.stroked.emit()
        return True

    # ---- vista ----

    def fit(self):
        w, h = self.area[2], self.area[3]
        if w <= 0 or h <= 0 or self.width() <= 0 or self.height() <= 0:
            return
        margin = 24
        scale = min((self.width() - margin) / w, (self.height() - margin) / h)
        self.scale = max(ZOOM_LIMITS[0], min(8.0, scale))
        self.offset = QPointF((self.width() - w * self.scale) / 2, (self.height() - h * self.scale) / 2)
        self._fitted = True
        self.update()

    def zoom_at(self, factor, anchor=None):
        anchor = QPointF(self.width() / 2, self.height() / 2) if anchor is None else QPointF(anchor)
        before = self.to_preview(anchor)
        self.scale = max(ZOOM_LIMITS[0], min(ZOOM_LIMITS[1], self.scale * factor))
        self.offset = anchor - QPointF(before.x() * self.scale, before.y() * self.scale)
        self.update()

    def to_preview(self, pos):
        return QPointF((pos.x() - self.offset.x()) / self.scale, (pos.y() - self.offset.y()) / self.scale)

    def _view_rect(self, x, y, w, h):
        return QRectF(self.offset.x() + x * self.scale, self.offset.y() + y * self.scale, w * self.scale,
                      h * self.scale)

    def set_light(self, light):
        self.light = light
        self.update()

    # ---- eventos ----

    def resizeEvent(self, event):
        if not self._fitted:
            self.fit()
        super().resizeEvent(event)

    def showEvent(self, event):
        if not self._fitted:
            self.fit()
        super().showEvent(event)

    def paintEvent(self, event):
        p = QPainter(self)
        p.fillRect(self.rect(), QColor(tokens(self.light).canvas))
        rect = self._view_rect(0, 0, self.area[2], self.area[3])
        p.fillRect(rect.adjusted(-2, -2, 3, 3), QColor(0, 0, 0, 45))
        p.fillRect(rect, checker_brush(self.light))
        if not self.image.isNull():
            p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform, self.scale < 1)
            p.drawImage(rect, self.image)
        p.setPen(QColor(tokens(self.light).border))
        p.drawRect(rect)
        ax, ay, aw, ah = self.area
        if (ax, ay, aw, ah) != (0, 0, *self.doc_size):  # camada além da tela: mostra a borda do documento
            pen = QPen(QColor(tokens(self.light).muted), 1, Qt.PenStyle.DashLine)
            pen.setCosmetic(True)
            p.setPen(pen)
            p.drawRect(self._view_rect(-ax, -ay, *self.doc_size))
        if self._mouse is not None and self._pan is None and not self._space:
            radius = self.brush["size"] * self.scale / 2
            black = QPen(QColor("black"), 1)
            black.setCosmetic(True)
            white = QPen(QColor("white"), 1, Qt.PenStyle.DashLine)
            white.setCosmetic(True)
            p.setBrush(Qt.BrushStyle.NoBrush)
            for pen in (black, white):
                p.setPen(pen)
                p.drawEllipse(self._mouse, radius, radius)

    def wheelEvent(self, event):
        steps = event.angleDelta().y() / 120.0
        if steps:
            self.zoom_at(1.2 ** steps, event.position())
        event.accept()

    def mousePressEvent(self, event):
        self._alt = bool(event.modifiers() & Qt.KeyboardModifier.AltModifier)
        button = event.button()
        if button == Qt.MouseButton.MiddleButton or (button == Qt.MouseButton.LeftButton and self._space):
            self._pan = (event.position(), QPointF(self.offset))
            self.setCursor(Qt.CursorShape.ClosedHandCursor)
            return
        if button != Qt.MouseButton.LeftButton:
            return
        self._last = self.to_preview(event.position())
        if self.tool != "push":  # as outras agem no lugar, e continuam com o botão parado
            self.apply(self._last.x(), self._last.y(), self._last.x(), self._last.y())
            self._repeat.start()

    def mouseMoveEvent(self, event):
        self._alt = bool(event.modifiers() & Qt.KeyboardModifier.AltModifier)
        old = self._mouse
        self._mouse = event.position()
        if self._pan is not None:
            start, offset = self._pan
            self.offset = offset + (event.position() - start)
            self.update()
            return
        if self._last is not None:
            point = self.to_preview(event.position())
            self.apply(self._last.x(), self._last.y(), point.x(), point.y())
            self._last = point
        self._update_cursor(old)

    def mouseReleaseEvent(self, event):
        if self._pan is not None and event.button() in (Qt.MouseButton.MiddleButton, Qt.MouseButton.LeftButton):
            self._pan = None
            self.setCursor(Qt.CursorShape.OpenHandCursor if self._space else Qt.CursorShape.CrossCursor)
            self.update()
            return
        if event.button() == Qt.MouseButton.LeftButton:
            self._repeat.stop()
            self._last = None

    def leaveEvent(self, event):
        old, self._mouse = self._mouse, None
        self._update_cursor(old)
        super().leaveEvent(event)

    def keyPressEvent(self, event):
        if event.key() == Qt.Key.Key_Space and not event.isAutoRepeat():
            self._space = True
            self.setCursor(Qt.CursorShape.OpenHandCursor)
            self.update()
            return
        super().keyPressEvent(event)

    def keyReleaseEvent(self, event):
        if event.key() == Qt.Key.Key_Space and not event.isAutoRepeat():
            self._space = False
            if self._pan is None:
                self.setCursor(Qt.CursorShape.CrossCursor)
            self.update()
            return
        super().keyReleaseEvent(event)

    def _repeat_dab(self):
        if self._last is None or self.tool == "push":
            self._repeat.stop()
            return
        self.apply(self._last.x(), self._last.y(), self._last.x(), self._last.y())

    def _update_cursor(self, old):
        """Repinta só em volta do círculo do pincel (antes e agora)."""
        radius = self.brush["size"] * self.scale / 2 + 3
        for point in (old, self._mouse):
            if point is not None:
                self.update(QRectF(point.x() - radius, point.y() - radius, 2 * radius, 2 * radius).toAlignedRect())


class LiquifyDialog(QDialog):
    """Ferramentas à esquerda, prévia no meio, opções do pincel e Aplicar/Cancelar à direita."""

    def __init__(self, parent, engine, area, doc_size, *, light=False, tool="push", brush=None):
        super().__init__(parent)
        self.setWindowTitle(tr("Liquefazer"))
        self.setMinimumSize(600, 420)
        if parent is not None:
            self.resize(max(600, int(parent.width() * 0.85)), max(420, int(parent.height() * 0.85)))
        self.engine = engine
        self.modified = False  # houve traço desde a abertura ou o último Reconstruir tudo
        self.view = LiquifyView(engine, area, doc_size, light=light)
        self.view.brush.update(brush or {})
        self.view.stroked.connect(self._stroked)
        root = QHBoxLayout(self)
        root.setContentsMargins(8, 8, 12, 12)
        root.setSpacing(10)

        tools = QVBoxLayout()
        tools.setSpacing(2)
        self._group = QButtonGroup(self)
        self.tool_buttons = {}
        for name, icon_name, label, key in TOOLS:
            label = tr(label)
            button = tool_button(icon_name, f"{label} ({key})", light=light, quiet=True)
            button.setCheckable(True)
            button.setAccessibleName(label)
            button.clicked.connect(lambda _checked=False, t=name: self.set_tool(t))
            self._group.addButton(button)
            self.tool_buttons[name] = button
            tools.addWidget(button)
            QShortcut(QKeySequence(key), self, activated=lambda t=name: self.set_tool(t))
        tools.addStretch(1)
        root.addLayout(tools)
        root.addWidget(self.view, 1)

        side = QWidget()
        side.setFixedWidth(250)
        column = QVBoxLayout(side)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(6)
        heading = QLabel(tr("Opções do pincel"))
        heading.setObjectName("sectionTitle")
        column.addWidget(heading)
        self.controls = {}
        for key, label, low, high, unit, tip in FIELDS:
            label, tip = tr(label), tr(tip)
            text = QLabel(label)
            control = NumberControl({"type": "int", "min": low, "max": high, "step": 1, "unit": unit},
                                    round(self.view.brush[key]))
            control.slider.setMinimumWidth(110)
            control.setToolTip(tip)
            control.setAccessibleName(label)
            control.changed.connect(lambda value, k=key: self._set(k, value))
            text.setBuddy(control)
            self.controls[key] = control
            column.addWidget(text)
            column.addWidget(control)
        column.addSpacing(8)
        heading = QLabel(tr("Reconstruir"))
        heading.setObjectName("sectionTitle")
        column.addWidget(heading)
        self.reset_button = QPushButton(tr("Reconstruir tudo"))
        self.reset_button.setToolTip(tr("Volta a camada inteira ao original, sem fechar a janela"))
        self.reset_button.setAutoDefault(False)  # Enter aplica, não reconstrói
        self.reset_button.clicked.connect(self.reset)
        column.addWidget(self.reset_button)
        column.addSpacing(8)
        note = QLabel(tr("Alt inverte girar, contrair e inflar. [ e ] mudam o tamanho. Roda do mouse aproxima; "
                      "espaço ou botão do meio movem a vista; Ctrl+0 encaixa. Aplicar grava um estado no histórico."))
        note.setObjectName("settingHelp")
        note.setWordWrap(True)
        column.addWidget(note)
        column.addStretch(1)
        _buttons(self, column)
        root.addWidget(side)

        QShortcut(QKeySequence("["), self, activated=lambda: self.step_size(-1))
        QShortcut(QKeySequence("]"), self, activated=lambda: self.step_size(1))
        QShortcut(QKeySequence("Ctrl+0"), self, activated=self.view.fit)
        QShortcut(QKeySequence("Ctrl++"), self, activated=lambda: self.view.zoom_at(1.25))
        QShortcut(QKeySequence("Ctrl+="), self, activated=lambda: self.view.zoom_at(1.25))
        QShortcut(QKeySequence("Ctrl+-"), self, activated=lambda: self.view.zoom_at(0.8))
        self.set_tool(tool if tool in self.tool_buttons else "push")
        self._sync_reset()
        self.view.setFocus()

    # ---- estado ----

    def tool(self):
        return self.view.tool

    def brush(self):
        return dict(self.view.brush)

    def set_tool(self, name):
        self.view.tool = name
        self.tool_buttons[name].setChecked(True)

    def set_value(self, key, value):
        """Testes e automação: muda um valor como o controle faria."""
        self.controls[key].set_value(value)
        self._set(key, value)

    def step_size(self, direction):
        size = self.view.brush["size"]
        size = size * SIZE_STEP if direction > 0 else size / SIZE_STEP
        self.set_value("size", max(2, min(int(LIQUIFY_MAX_SIZE), round(size))))

    def reset(self):
        if self.engine.liquify_reset():
            self.view.reload()
            self.modified = False
            self._sync_reset()

    def _set(self, key, value):
        self.view.brush[key] = float(value)
        self.view.update()

    def _stroked(self):
        if not self.modified:
            self.modified = True
            self._sync_reset()

    def _sync_reset(self):
        self.reset_button.setEnabled(self.modified)
