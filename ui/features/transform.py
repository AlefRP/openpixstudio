"""Canvas transform interaction; previews and resampling are owned by C."""

import ctypes as C
import math

from PySide6.QtCore import QObject, QPointF, QRectF, Qt, QTimer
from PySide6.QtGui import QColor, QImage, QPainter, QPainterPath, QPen
from PySide6.QtWidgets import QComboBox, QFrame, QHBoxLayout, QLabel, QPushButton

from ui.translations import tr
from ui.themes import tokens


def can_transform(state):
    doc = state.get("doc")
    if not doc:
        return False
    layer = doc["layers"][doc["active"]]
    editable = (layer.get("kind", 0) == 0 and not layer["generated"]) or layer.get("shape")  # forma: o caminho
    return bool(editable) and not layer.get("effective_locked", layer["locked"])


def can_transform_selection(state):
    doc = state.get("doc")
    return bool(doc and doc.get("selection_bounds"))


# Modos da barra (especificacao/17). No modo Livre, Ctrl + canto distorce e Ctrl + lateral inclina.
FREE, SKEW, DISTORT, PERSPECTIVE = range(4)
MODES = ("Livre", "Inclinar", "Distorcer", "Perspectiva")
CORNER_OF = {0: 0, 2: 1, 4: 2, 6: 3}             # alça → canto (sup. esq., sup. dir., inf. dir., inf. esq.)
SIDE_OF = {1: (0, 1), 3: (1, 2), 5: (2, 3), 7: (3, 0)}  # alça lateral → seus dois cantos


class CanvasTransform(QObject):
    """Eight resize handles, translation and a rotation handle in logical pixels.

    A preview is an independent native composition. The original document remains
    untouched until Enter/Apply. Any external change drops this interaction.
    """

    DIRECTIONS = ((-1, -1), (0, -1), (1, -1), (1, 0),
                  (1, 1), (0, 1), (-1, 1), (-1, 0))

    def __init__(self, canvas):
        super().__init__(canvas)
        self.canvas = canvas
        self.engine = canvas.engine
        self.active = False
        self.preview = QImage()
        self.preview_full = True
        self.drag = None
        self.timer = QTimer(self)
        self.timer.setSingleShot(True)
        self.timer.timeout.connect(self.render_preview)
        self.bar = QFrame(canvas)
        self.bar.setObjectName("transformBar")
        row = QHBoxLayout(self.bar)
        row.setContentsMargins(6, 4, 6, 4)
        self.label = QLabel()
        row.addWidget(self.label)
        self.apply_button = QPushButton(tr("Aplicar"))
        self.apply_button.setObjectName("primary")
        self.apply_button.setToolTip(tr("Aplicar transformação (Enter)"))
        self.apply_button.clicked.connect(self.commit)
        self.mode_box = QComboBox()
        self.mode_box.addItems([tr(name) for name in MODES])
        self.mode_box.setToolTip(tr("Livre: escala e giro (Ctrl + canto distorce, Ctrl + lateral inclina)"))
        self.mode_box.currentIndexChanged.connect(lambda _: self.canvas.setFocus())
        row.addWidget(self.mode_box)
        cancel = QPushButton(tr("Cancelar"))
        cancel.setToolTip(tr("Cancelar transformação (Esc)"))
        cancel.clicked.connect(self.cancel)
        row.addWidget(self.apply_button)
        row.addWidget(cancel)
        self.bar.hide()

    @staticmethod
    def key_for(state):
        doc = state.get("doc")
        if not doc:
            return None
        layer = doc["layers"][doc["active"]]
        return doc["id"], doc["version"], doc["active"], layer.get("id"), state["tool"]

    def begin(self, mode=FREE, target="layer"):
        """Começa a transformar a camada ativa ou (target="selection") a seleção."""
        self.cancel()
        state = self.engine.state()
        if not (can_transform_selection(state) if target == "selection" else can_transform(state)):
            return False
        self.target = target
        self.state_key = self.key_for(state)
        doc = state["doc"]
        if target == "selection":
            x, y, self.width, self.height = doc["selection_bounds"]
        elif doc["layers"][doc["active"]].get("shape"):  # camada de forma: a caixa do caminho, sem reamostrar
            bounds = self.engine.layer_path_bounds(doc["active"])
            if not bounds or bounds[2] <= bounds[0] or bounds[3] <= bounds[1]:
                return False
            self.target = target = "shape"
            x, y, self.width, self.height = bounds[0], bounds[1], bounds[2] - bounds[0], bounds[3] - bounds[1]
        else:
            layer = doc["layers"][doc["active"]]
            x, y, self.width, self.height = layer["x"], layer["y"], layer["w"], layer["h"]
        self.origin = QPointF(x + self.width / 2, y + self.height / 2)
        self.sx = self.sy = 1.0
        self.angle = self.dx = self.dy = 0.0
        self.quad = None  # quatro cantos livres (documento) depois de inclinar/distorcer/perspectiva
        self.mode_box.blockSignals(True)
        self.mode_box.setCurrentIndex(mode)
        self.mode_box.blockSignals(False)
        self.active = True
        self.valid = True
        # Coalesce drags. Larger documents receive fewer full-resolution previews.
        self.timer.setInterval(80 if doc["w"] * doc["h"] > 1_000_000 else 30)
        self.preview = self.canvas.image.copy()
        self.preview_full = True  # o primeiro quadro vem inteiro: a moldura do motor pode ser de antes
        self.label.setText({"selection": tr("Transformar seleção"), "shape": tr("Transformar forma")}.get(target, "Transformar"))
        self.bar.setToolTip(tr("Arraste os cantos ou laterais. Shift mantém proporções; a alça circular gira. "
                            "Ctrl + canto distorce; Ctrl + lateral inclina."))
        self.bar.show()
        self.layout_bar()
        self.canvas.setFocus()
        self.canvas.update()
        return True

    def layout_bar(self):
        t = tokens(self.canvas.light)
        self.bar.setStyleSheet(f"QFrame#transformBar {{ background: {t.panel}; border: 1px solid {t.control_border}; border-radius: 4px; }}")
        self.label.setVisible(self.canvas.width() >= 400)
        self.bar.adjustSize()
        self.bar.move(max(22, (self.canvas.width() - self.bar.width()) // 2),
                      max(22, self.canvas.height() - self.bar.height() - 8))
        self.bar.raise_()

    def sync(self, state):
        if self.active and self.key_for(state) != self.state_key:
            self.cancel()

    def cancel(self):
        self.timer.stop()
        was_active = self.active
        self.active = False
        self.drag = None
        self.preview = QImage()
        self.bar.hide()
        if was_active and getattr(self, "target", "layer") == "layer":
            # Invalid geometry releases the native scratch preview without editing.
            self.engine.call("transform_preview", 0.0, 0.0, 0.0, 0, 0)
        elif was_active and self.target == "shape":
            self.engine.shape_transform_preview(None)
        self.canvas.unsetCursor()
        self.canvas.update()

    def commit(self):
        if not self.active:
            return
        if self.key_for(self.engine.state()) != self.state_key:
            self.cancel()
            return
        self.render_preview()
        if not self.valid:
            return
        corners = [(p.x(), p.y()) for p in self.corners()]
        args = (self.sx, self.sy, self.angle, round(self.dx), round(self.dy))
        selection, quad = self.target == "selection", self.quad is not None
        self.cancel()
        if selection:
            self.engine.transform_selection(corners)
        elif self.target == "shape":  # forma: escala, giro e cantos livres viram o caminho novo
            self.engine.shape_transform(corners)
        elif quad:
            self.engine.transform_quad(corners)
        else:
            self.engine.call("transform", *args)  # escala e giro exatos (quartos de volta sem reamostrar)
        self.canvas.changed.emit()
        self.canvas.setFocus()

    def render_preview(self):
        self.timer.stop()
        if not self.active:
            return
        state = self.engine.state()
        if self.key_for(state) != self.state_key:
            self.cancel()
            return
        if self.target == "selection":  # a seleção só mostra o quadro: não há pixels para prever
            self.valid = self.quad is None or self._convex()
            self.apply_button.setEnabled(self.valid)
            self.canvas.update()
            return
        if self.target == "shape":
            pointer = self.engine.shape_transform_preview([(p.x(), p.y()) for p in self.corners()])
        elif self.quad is not None:
            pointer = self.engine.transform_quad_preview([(p.x(), p.y()) for p in self.quad])
        else:
            pointer = self.engine.call("transform_preview", self.sx, self.sy, self.angle,
                                       round(self.dx), round(self.dy))
        self.valid = bool(pointer)
        self.apply_button.setEnabled(self.valid)
        if pointer:
            self._copy_preview(pointer, state["doc"], self.target != "shape")
            self.label.setText(tr("Cantos livres") if self.quad is not None else
                               f"{self.sx * 100:.0f}% × {self.sy * 100:.0f}% · {self.angle:.0f}°")
        else:
            self.label.setText(tr("Forma inválida") if self.quad is not None else tr("Tamanho inválido"))
        self.canvas.update()

    def _copy_preview(self, pointer, doc, by_area):
        """Copia o quadro da prévia; na camada, só a área que o motor refez desde o anterior."""
        width, height = doc["w"], doc["h"]
        stride = width * 4
        rect = (C.c_int * 4)()
        partial = (by_area and not self.preview_full and self.engine.call("transform_preview_area", rect)
                   and self.preview.width() == width and self.preview.height() == height
                   and (rect[2], rect[3]) != (width, height))
        self.preview_full = False
        if not partial:
            buf = (C.c_ubyte * (stride * height)).from_address(pointer)
            self.preview = QImage(buf, width, height, stride, QImage.Format.Format_RGBA8888).copy()
            return
        x, y, w, h = rect
        if w <= 0 or h <= 0:
            return
        buf = (C.c_ubyte * ((h - 1) * stride + w * 4)).from_address(pointer + y * stride + x * 4)
        part = QImage(buf, w, h, stride, QImage.Format.Format_RGBA8888)
        painter = QPainter(self.preview)
        painter.setCompositionMode(QPainter.CompositionMode.CompositionMode_Source)
        painter.drawImage(x, y, part)
        painter.end()

    def document_point(self, point):
        doc = self.canvas.state["doc"]
        return QPointF((point.x() - doc["x"] - 20) / doc["zoom"],
                       (point.y() - doc["y"] - 20) / doc["zoom"])

    def screen_point(self, point):
        doc = self.canvas.state["doc"]
        return QPointF(point.x() * doc["zoom"] + doc["x"] + 20,
                       point.y() * doc["zoom"] + doc["y"] + 20)

    @staticmethod
    def rotated(point, angle):
        c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        return QPointF(c * point.x() - s * point.y(), s * point.x() + c * point.y())

    def center(self):
        if self.quad is not None:
            return sum(self.quad, QPointF()) / 4
        return self.origin + QPointF(round(self.dx), round(self.dy))

    def corners(self):
        """Quatro cantos no documento: sup. esq., sup. dir., inf. dir., inf. esq."""
        if self.quad is not None:
            return list(self.quad)
        center = self.center()
        return [center + self.rotated(QPointF(x * self.width * self.sx / 2, y * self.height * self.sy / 2), self.angle)
                for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]

    def _convex(self):
        quad, sign = self.corners(), 0
        for i in range(4):
            a, b, c = quad[i], quad[(i + 1) % 4], quad[(i + 2) % 4]
            cross = (b.x() - a.x()) * (c.y() - b.y()) - (b.y() - a.y()) * (c.x() - b.x())
            if abs(cross) < 1e-9 or (sign and (cross > 0) != (sign > 0)):
                return False
            sign = cross
        return True

    def handles(self):
        c = self.corners()
        middle = [(c[0] + c[1]) / 2, (c[1] + c[2]) / 2, (c[2] + c[3]) / 2, (c[3] + c[0]) / 2]
        doc_points = [c[0], middle[0], c[1], middle[1], c[2], middle[2], c[3], middle[3]]
        points = [self.screen_point(p) for p in doc_points]
        z = self.canvas.state["doc"]["zoom"]
        up = middle[0] - self.center()
        length = math.hypot(up.x(), up.y()) or 1.0
        points.append(self.screen_point(middle[0] + up * (28 / z / length)))
        return points

    def frame(self):
        points = self.handles()
        path = QPainterPath(points[0])
        for i in (2, 4, 6):
            path.lineTo(points[i])
        path.closeSubpath()
        return path

    def hit(self, point):
        for index, handle in enumerate(self.handles()):
            if (handle - point).manhattanLength() <= 12:
                return index
        return 9 if self.frame().contains(point) else None

    def paint(self, painter):
        if not self.active:
            return
        t = tokens(self.canvas.light)
        painter.save()
        painter.setClipRect(20, 20, self.canvas.width() - 20, self.canvas.height() - 20)
        painter.setPen(QPen(QColor(t.accent), 1.5))
        painter.setBrush(Qt.BrushStyle.NoBrush)
        painter.drawPath(self.frame())
        points = self.handles()
        painter.drawLine(points[1], points[8])
        painter.setBrush(QColor(t.field))
        for point in points[:8]:
            painter.drawRect(QRectF(point.x() - 4, point.y() - 4, 8, 8))
        painter.drawEllipse(points[8], 5, 5)
        painter.restore()

    def press(self, event):
        if not self.active:
            return False
        if event.button() != Qt.MouseButton.LeftButton:
            return True
        handle = self.hit(event.position())
        if handle is not None:
            start = self.document_point(event.position())
            mode = self._mode_for(handle, event.modifiers())
            if mode != FREE and self.quad is None:
                self.quad = self.corners()  # daqui em diante, os cantos são livres
            self.drag = (handle, start, self.sx, self.sy, self.angle, self.dx, self.dy,
                         list(self.quad) if self.quad is not None else None, mode)
        return True

    def _mode_for(self, handle, modifiers):
        mode = self.mode_box.currentIndex()
        if mode == FREE and modifiers & Qt.KeyboardModifier.ControlModifier:
            if handle in CORNER_OF:
                both = Qt.KeyboardModifier.AltModifier | Qt.KeyboardModifier.ShiftModifier
                return PERSPECTIVE if modifiers & both == both else DISTORT
            if handle in SIDE_OF:
                return SKEW
        return mode

    def _move_quad(self, handle, start, point, initial, mode):
        delta = point - start
        quad = [QPointF(p) for p in initial]
        if handle == 9:
            quad = [p + delta for p in quad]
        elif handle == 8:
            center = sum(initial, QPointF()) / 4
            a, b = start - center, point - center
            turn = math.atan2(b.y(), b.x()) - math.atan2(a.y(), a.x())
            c, s = math.cos(turn), math.sin(turn)
            quad = [center + QPointF(c * (p - center).x() - s * (p - center).y(),
                                     s * (p - center).x() + c * (p - center).y()) for p in initial]
        elif handle in CORNER_OF:
            i = CORNER_OF[handle]
            if mode == PERSPECTIVE:
                # o canto anda num eixo e o vizinho do mesmo lado anda ao contrário: trapézio
                horizontal = abs(delta.x()) >= abs(delta.y())
                j = {0: 1, 1: 0, 2: 3, 3: 2}[i] if horizontal else {0: 3, 3: 0, 1: 2, 2: 1}[i]
                step = QPointF(delta.x(), 0) if horizontal else QPointF(0, delta.y())
                quad[i] += step
                quad[j] -= step
            elif mode == SKEW:
                quad[i] += QPointF(delta.x(), 0) if abs(delta.x()) >= abs(delta.y()) else QPointF(0, delta.y())
            else:
                quad[i] += delta
        elif handle in SIDE_OF:
            i, j = SIDE_OF[handle]
            if mode in (SKEW, PERSPECTIVE, FREE):  # inclinar: o lado desliza na própria direção
                side = initial[j] - initial[i]
                length2 = side.x() ** 2 + side.y() ** 2 or 1.0
                along = (delta.x() * side.x() + delta.y() * side.y()) / length2
                delta = side * along
            quad[i] += delta
            quad[j] += delta
        self.quad = quad

    def move(self, event):
        if not self.active:
            return False
        if self.drag is None:
            hit = self.hit(event.position())
            self.canvas.setCursor(Qt.CursorShape.SizeAllCursor if hit == 9 else
                                  Qt.CursorShape.CrossCursor if hit is not None else Qt.CursorShape.ArrowCursor)
            return True
        handle, start, sx, sy, angle, dx, dy, initial, mode = self.drag
        point = self.document_point(event.position())
        if initial is not None:
            self._move_quad(handle, start, point, initial, mode)
            if not self.timer.isActive():
                self.timer.start()
            self.canvas.update()
            return True
        center = self.origin + QPointF(dx, dy)
        if handle == 9:
            delta = point - start
            self.dx, self.dy = dx + delta.x(), dy + delta.y()
        elif handle == 8:
            initial, current = start - center, point - center
            self.angle = angle + math.degrees(math.atan2(current.y(), current.x()) - math.atan2(initial.y(), initial.x()))
            if event.modifiers() & Qt.KeyboardModifier.ShiftModifier:
                self.angle = round(self.angle / 15) * 15
        else:
            hx, hy = self.DIRECTIONS[handle]
            local = self.rotated(point - center, -angle)
            nw = max(1.0, local.x() * hx + self.width * sx / 2) if hx else self.width * sx
            nh = max(1.0, local.y() * hy + self.height * sy / 2) if hy else self.height * sy
            nsx, nsy = min(32, nw / self.width), min(32, nh / self.height)
            if hx and hy and event.modifiers() & Qt.KeyboardModifier.ShiftModifier:
                factor = max(nsx / sx, nsy / sy)
                nsx, nsy = sx * factor, sy * factor
            shift = self.rotated(QPointF(hx * self.width * (nsx - sx) / 2,
                                        hy * self.height * (nsy - sy) / 2), angle)
            self.sx, self.sy = nsx, nsy
            self.dx, self.dy = dx + shift.x(), dy + shift.y()
        if not self.timer.isActive():
            self.timer.start()
        self.canvas.update()
        return True

    def release(self, event):
        if not self.active:
            return False
        if self.drag is not None:
            self.move(event)
            self.drag = None
            self.render_preview()
        return True

    def key(self, event):
        if not self.active:
            return False
        if event.key() in (Qt.Key.Key_Return, Qt.Key.Key_Enter):
            self.commit()
        elif event.key() == Qt.Key.Key_Escape:
            self.cancel()
        return True
