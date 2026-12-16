"""Canvas com apresentação na GPU (Qt OpenGL) reutilizando a pintura do canvas CPU."""

import os
from PySide6.QtCore import Signal
from PySide6.QtGui import QOpenGLContext, QPainter
from PySide6.QtOpenGLWidgets import QOpenGLWidget
from PySide6.QtWidgets import QApplication
from ui.components.canvas import Canvas, CanvasBase

OFF_PLATFORMS = {"offscreen", "minimal", "minimalegl"}


def gpu_available():
    """Há contexto OpenGL 2.0+ real; o offscreen/minimal e OPENPIXSTUDIO_CANVAS=software usam CPU."""
    mode = os.environ.get("OPENPIXSTUDIO_CANVAS", "auto").strip().lower()
    if mode in ("software", "cpu", "off", "0", "false"):
        return False
    app = QApplication.instance()
    if app is None or app.platformName() in OFF_PLATFORMS:
        return False
    context = QOpenGLContext()
    if not context.create():
        return False
    return context.isValid() and context.format().majorVersion() >= 2


class CanvasGL(CanvasBase, QOpenGLWidget):
    changed = Signal()
    hovered = Signal(object)

    def __init__(self, engine):
        super().__init__(engine)
        self.gpu = True

    def paintGL(self):
        p = QPainter(self)
        try:
            self.paint_canvas(p)
        finally:
            p.end()


def make_canvas(engine):
    """Devolve o canvas GPU quando disponível; caso contrário o canvas CPU."""
    return CanvasGL(engine) if gpu_available() else Canvas(engine)