import ctypes as C
import math
from PySide6.QtCore import QEvent, Qt, QRectF, QPointF, Signal
from PySide6.QtGui import QColor, QInputDevice, QPainter, QPen, QBrush, QPixmap, QImage, QPainterPath
from PySide6.QtWidgets import QWidget
from ui.style import checker_brush
from ui.themes import tokens


def modifiers(event):
    m = event.modifiers()
    return (
        (1 if m & Qt.KeyboardModifier.ShiftModifier else 0)
        | (2 if m & Qt.KeyboardModifier.ControlModifier else 0)
        | (4 if m & Qt.KeyboardModifier.AltModifier else 0)
    )


class CanvasBase:
    def __init__(self, engine):
        super().__init__()
        self.engine = engine
        self.transform = None
        # Interações da interface (guias) recebem o mouse antes do motor; cada uma
        # tem press/move/release(event) -> bool e paint(painter).
        self.interactions = []
        # Imagem mostrada no lugar da composição enquanto uma interação edita algo fora do
        # documento (texto na tela: a composição sem a camada aberta). None = a composição.
        self.override = None
        self.state = {}
        # Verdadeiro entre um redimensionamento e o sync seguinte: ver resizeEvent.
        self.view_stale = False
        self.light = False
        self.show_grid = False
        self.show_pixel_grid = True
        self.grid_step = 32  # px do documento
        self.setMinimumSize(180, 140)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.setMouseTracking(True)
        # Pressão da caneta: o evento de tablet é ignorado para o Qt gerar o de mouse
        # equivalente (guias e transformação seguem iguais); a pressão vai junto.
        self.pen_pressure = 1.0
        self._pen_time = None
        self.image = QImage()
        self.image_key = None
        self.image_frame = 0  # último quadro da composição copiado (qx_pixels_since)
        self.outline_key = None
        self.outline = QPainterPath()
        self.gpu = False


    def sync(self, state):
        if self.view_stale:
            state = self.engine.state()  # o retrato recebido é anterior ao viewport atual
            self.view_stale = False
        if self.transform is not None:
            self.transform.sync(state)
        self.state = state
        d = state.get("doc")
        if d:
            key = (d["id"], d["version"])
            if key != self.image_key:
                self._copy_image(d)
                self.image_key = key
            outline_key = (d["id"], d["serial"], d.get("selection_preview", 0))
            if outline_key != self.outline_key:
                n = C.c_int()
                v = self.engine.call("outline", C.byref(n))
                self.outline = QPainterPath()
                for i in range(n.value):
                    self.outline.moveTo(v[i * 4], v[i * 4 + 1])
                    self.outline.lineTo(v[i * 4 + 2], v[i * 4 + 3])
                self.outline_key = outline_key
        self.update()

    def _copy_image(self, d):
        """Copia da composição do motor só a área que mudou desde a última cópia.

        O buffer do motor vale até a próxima chamada; a cópia própria (self.image) é que
        fica para pintar. Outro documento ou outro tamanho: o motor devolve a área inteira."""
        width, height = d["w"], d["h"]
        same = (self.image_key is not None and self.image_key[0] == d["id"]
                and self.image.width() == width and self.image.height() == height)
        frame = C.c_uint(self.image_frame if same else 0)
        rect = (C.c_int * 4)()
        ptr = self.engine.call("pixels_since", C.byref(frame), rect)
        if not ptr:
            return
        x, y, w, h = rect
        self.image_frame = frame.value
        stride = width * 4
        if not same or (w, h) == (width, height):
            buf = (C.c_ubyte * (stride * height)).from_address(ptr)
            self.image = QImage(buf, width, height, stride, QImage.Format.Format_RGBA8888).copy()
        elif w > 0 and h > 0:
            offset = y * stride + x * 4
            buf = (C.c_ubyte * ((h - 1) * stride + w * 4)).from_address(ptr + offset)
            part = QImage(buf, w, h, stride, QImage.Format.Format_RGBA8888)
            p = QPainter(self.image)
            p.setCompositionMode(QPainter.CompositionMode.CompositionMode_Source)
            p.drawImage(x, y, part)
            p.end()

    def resizeEvent(self, event):
        # QOpenGLWidget redimensiona a textura de composição aqui; o Canvas CPU ignora.
        super().resizeEvent(event)
        if self.transform is not None:
            self.transform.layout_bar()
        for interaction in self.interactions:  # barras flutuantes (texto) acompanham o tamanho
            if hasattr(interaction, "layout_bar"):
                interaction.layout_bar()
        self.engine.call(
            "viewport", max(1, self.width() - 20), max(1, self.height() - 20)
        )
        # Com o novo viewport o motor recentra o documento, então um retrato tirado
        # antes deste momento traz o deslocamento anterior. Converter clique em ponto
        # do documento (texto, guias, transformação) lê o deslocamento do retrato, e um
        # redimensionamento no meio de um refresh entregaria o valor velho: marcar aqui
        # faz o próximo sync reler o deslocamento do motor.
        self.view_stale = True
        self.changed.emit()

    def paint_canvas(self, p):
        p.fillRect(self.rect(), QColor(tokens(self.light).canvas))
        d = self.state.get("doc")
        if not d:
            return
        p.save()
        p.setClipRect(20, 20, self.width() - 20, self.height() - 20)
        z = d["zoom"]
        x = d["x"] + 20
        y = d["y"] + 20
        rect = QRectF(x, y, d["w"] * z, d["h"] * z)
        p.fillRect(rect.adjusted(-2, -2, 3, 3), QColor(0, 0, 0, 45))
        p.fillRect(rect, checker_brush(self.light))
        p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform, z < 1)
        image = (self.transform.preview if self.transform is not None and self.transform.active
                 else self.override if self.override is not None else self.image)
        self._draw_image(p, rect, image, z)
        p.setPen(QColor(tokens(self.light).border))
        p.drawRect(rect)
        self._paint_grid(p, x, y, z, d)
        p.translate(x, y)
        p.scale(z, z)
        black = QPen(QColor("black"), 1)
        black.setCosmetic(True)
        white = QPen(QColor("white"), 1, Qt.PenStyle.DashLine)
        white.setCosmetic(True)
        if not d.get("quick_mask"):  # na máscara rápida a seleção aparece como tinta vermelha
            p.setPen(black)
            p.drawPath(self.outline)
            p.setPen(white)
            p.drawPath(self.outline)
        for overlay in self.state.get("overlays", []):
            k = overlay["kind"]
            a, b, c, dv = overlay["rect"]
            path = QPainterPath()
            if k in (0, 4):
                crop = QRectF(QPointF(a, b), QPointF(c, dv)).normalized()
                path.addRect(crop)
                if k == 4:
                    shade = QPainterPath()
                    shade.addRect(QRectF(0, 0, d["w"], d["h"]))
                    shade.addRect(crop)
                    p.fillPath(shade, QColor(0, 0, 0, 130))
            elif k == 1:
                path.addEllipse(QRectF(QPointF(a, b), QPointF(c, dv)).normalized())
            elif k == 5:
                path.addEllipse(QPointF(a, b), c, c)
            elif k == 3:
                path.moveTo(a, b)
                path.lineTo(c, dv)
            elif k == 2:
                pts = overlay["points"]
                if pts:
                    path.moveTo(pts[0], pts[1])
                    for i in range(2, len(pts), 2):
                        path.lineTo(pts[i], pts[i + 1])
            elif k == 6:  # segmentos soltos: contorno da forma e alças
                pts = overlay["points"]
                for i in range(0, len(pts) - 3, 4):
                    path.moveTo(pts[i], pts[i + 1])
                    path.lineTo(pts[i + 2], pts[i + 3])
            elif k == 7:  # marcadores do tamanho da tela: âncoras e pontas de alça
                self._paint_marks(p, overlay["points"], int(a), z)
                continue
            p.setPen(black)
            p.drawPath(path)
            p.setPen(white)
            p.drawPath(path)
        p.restore()
        for interaction in self.interactions:
            interaction.paint(p)
        if self.transform is not None:
            self.transform.paint(p)
        # Rulers use document coordinates and the same pan/zoom as the native tools.
        p.fillRect(
            0, 0, self.width(), 20, QColor(tokens(self.light).ruler)
        )
        p.fillRect(
            0, 0, 20, self.height(), QColor(tokens(self.light).ruler)
        )
        p.setPen(QColor(tokens(self.light).muted))
        p.drawLine(20, 20, self.width(), 20)
        p.drawLine(20, 20, 20, self.height())
        raw = 70 / z
        power = 10 ** math.floor(math.log10(raw))
        step = next(v * power for v in (1, 2, 5, 10) if v * power >= raw)
        for horizontal, origin, extent in [
            (True, x, self.width()),
            (False, y, self.height()),
        ]:
            start = math.floor((20 - origin) / z / step) * step
            value = start
            while origin + value * z < extent:
                pos = origin + value * z
                if pos >= 20:
                    if horizontal:
                        p.drawLine(QPointF(pos, 13), QPointF(pos, 20))
                        p.drawText(QPointF(pos + 3, 11), str(round(value)))
                    else:
                        p.drawLine(QPointF(13, pos), QPointF(20, pos))
                        p.save()
                        p.translate(11, pos - 3)
                        p.rotate(-90)
                        p.drawText(QPointF(0, 0), str(round(value)))
                        p.restore()
                value += step
        p.fillRect(0, 0, 20, 20, QColor(tokens(self.light).ruler))

    def _draw_image(self, p, rect, image, zoom):
        """Desenha o documento; na GPU, imagens maiores que a textura vão em blocos.

        O bloco tem 1 px de folga quando a redução usa interpolação suave, para a
        amostra da emenda ser a mesma dos vizinhos. O CPU desenha a QImage inteira."""
        if not self.gpu or image.isNull() or (image.width() <= 4096 and image.height() <= 4096):
            p.drawImage(rect, image)
            return
        iw, ih = image.width(), image.height()
        scale_x = rect.width() / iw
        scale_y = rect.height() / ih
        smooth = zoom < 1
        tile = 4096
        for sy in range(0, ih, tile):
            sh = min(tile, ih - sy)
            ey0 = max(0, sy - 1) if smooth and sy > 0 else sy
            ey1 = min(ih, sy + sh + 1) if smooth and sy + sh < ih else sy + sh
            for sx in range(0, iw, tile):
                sw = min(tile, iw - sx)
                ex0 = max(0, sx - 1) if smooth and sx > 0 else sx
                ex1 = min(iw, sx + sw + 1) if smooth and sx + sw < iw else sx + sw
                p.drawImage(
                    QRectF(rect.x() + ex0 * scale_x, rect.y() + ey0 * scale_y,
                           (ex1 - ex0) * scale_x, (ey1 - ey0) * scale_y),
                    image, QRectF(ex0, ey0, ex1 - ex0, ey1 - ey0),
                )

    @staticmethod
    def _paint_marks(p, pts, mark, z):
        """Âncoras (quadrado vazio; cheio = escolhida) e pontas de alça (círculo), 7 px na tela."""
        half = 3.5 / z
        outline = QPen(QColor("black"), 1)
        outline.setCosmetic(True)
        p.setPen(outline)
        p.setBrush(QColor("black") if mark == 1 else QColor("white"))
        for i in range(0, len(pts) - 1, 2):
            box = QRectF(pts[i] - half, pts[i + 1] - half, half * 2, half * 2)
            if mark == 2:
                p.drawEllipse(box)
            else:
                p.drawRect(box)
        p.setBrush(Qt.BrushStyle.NoBrush)

    def _paint_grid(self, p, x, y, z, d):
        """Grade de linhas (Exibir › Grade) e grade de pixels a partir de 800%; só apresentação."""
        lines = []
        if self.show_grid and self.grid_step * z >= 4:
            color = QColor(tokens(self.light).muted)
            color.setAlpha(110)
            lines.append((self.grid_step, color))
        if self.show_pixel_grid and z >= 8:
            color = QColor(tokens(self.light).muted)
            color.setAlpha(45)
            lines.append((1, color))
        for step, color in lines:
            pen = QPen(color, 1)
            pen.setCosmetic(True)
            p.setPen(pen)
            for gx in range(0, d["w"] + 1, step):
                p.drawLine(QPointF(x + gx * z, y), QPointF(x + gx * z, y + d["h"] * z))
            for gy in range(0, d["h"] + 1, step):
                p.drawLine(QPointF(x, y + gy * z), QPointF(x + d["w"] * z, y + gy * z))

    def tabletEvent(self, event):
        if event.type() != QEvent.Type.TabletRelease:  # ao soltar vale a última pressão do traço
            self.pen_pressure = min(max(event.pressure(), 0.0), 1.0)
        self._pen_time = event.timestamp()
        event.ignore()

    def pressure(self, event):
        """Pressão da caneta se o evento de mouse veio dela; mouse comum desenha com 1."""
        device = event.pointingDevice()
        pen = device is not None and device.type() in (
            QInputDevice.DeviceType.Stylus,
            QInputDevice.DeviceType.Airbrush,
        )
        synthesized = (
            event.source() == Qt.MouseEventSource.MouseEventSynthesizedByQt
            and event.timestamp() == self._pen_time
        )
        return self.pen_pressure if pen or synthesized else 1.0

    def pointer(self, event, kind):
        button = {
            Qt.MouseButton.LeftButton: 0,
            Qt.MouseButton.RightButton: 1,
            Qt.MouseButton.MiddleButton: 2,
        }.get(event.button(), 0)
        self.engine.call(
            "pointer_pressure",
            kind,
            event.position().x() - 20,
            event.position().y() - 20,
            button,
            modifiers(event),
            self.pressure(event),
        )
        self.changed.emit()

    def mousePressEvent(self, event):
        self.setFocus()
        if self.transform is not None and self.transform.press(event):
            return
        if any(interaction.press(event) for interaction in self.interactions):
            return
        self.pointer(event, 0)

    def mouseMoveEvent(self, event):
        self.hovered.emit(QPointF(event.position().x() - 20, event.position().y() - 20))
        if self.transform is not None and self.transform.move(event):
            return
        if any(interaction.move(event) for interaction in self.interactions):
            return
        self.pointer(event, 1)

    def mouseDoubleClickEvent(self, event):
        # Qt replaces the second press with a double-click event. Close the
        # native polygon after recording the final vertex, using its Enter path.
        from ui.native import TOOL_POLYGON_LASSO
        if self.state.get("tool") == TOOL_POLYGON_LASSO:
            self.pointer(event, 0)
            self.engine.call("key", 257, modifiers(event))
            self.changed.emit()
            event.accept()
        else:
            self.mousePressEvent(event)

    def mouseReleaseEvent(self, event):
        if self.transform is not None and self.transform.release(event):
            return
        if any(interaction.release(event) for interaction in self.interactions):
            return
        self.pointer(event, 2)

    def leaveEvent(self, event):
        self.hovered.emit(None)
        self.engine.call("pointer", 3, 0, 0, 0, 0)
        self.changed.emit()

    def wheelEvent(self, event):
        self.engine.call(
            "scroll",
            event.position().x() - 20,
            event.position().y() - 20,
            event.angleDelta().y() / 120,
        )
        self.changed.emit()
        event.accept()

    def keyPressEvent(self, event):
        if self.transform is not None and self.transform.key(event):
            event.accept()
            return
        if event.key() == Qt.Key.Key_Space:
            self.engine.call("space", 1)
        else:
            keys = {
                Qt.Key.Key_Escape: 256,
                Qt.Key.Key_Return: 257,
                Qt.Key.Key_Enter: 257,
                Qt.Key.Key_Backspace: 259,
                Qt.Key.Key_Delete: 260,
                Qt.Key.Key_Left: 261,
                Qt.Key.Key_Right: 262,
                Qt.Key.Key_Up: 263,
                Qt.Key.Key_Down: 264,
            }
            self.engine.call(
                "key", keys.get(event.key(), event.key()), modifiers(event)
            )
        self.changed.emit()
        event.accept()

    def keyReleaseEvent(self, event):
        if event.key() == Qt.Key.Key_Space:
            self.engine.call("space", 0)
        self.changed.emit()


class Canvas(CanvasBase, QWidget):
    changed = Signal()
    # posição do mouse na área de desenho (sem a régua), QPointF; None ao sair (painel Info)
    hovered = Signal(object)

    def paintEvent(self, event):
        p = QPainter(self)
        try:
            self.paint_canvas(p)
        finally:
            p.end()
