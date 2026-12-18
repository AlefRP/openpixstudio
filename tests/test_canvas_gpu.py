"""Canvas: fallback software (QWidget/QPainter) e variante GPU (QOpenGLWidget).

Não define QT_QPA_PLATFORM: tools/check.ps1 já roda com offscreen e o teste da GPU
pode ser executado manualmente na plataforma Windows real."""

import os
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from PySide6.QtCore import QEvent
from PySide6.QtGui import QColor
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication

from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.components.canvas import Canvas, CanvasBase
from ui.components.canvas_gl import CanvasGL, OFF_PLATFORMS, gpu_available, make_canvas
from ui.native import CMD, Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])


class CanvasSelection(unittest.TestCase):
    def test_software_switch_returns_cpu_canvas(self):
        """`OPENPIXSTUDIO_CANVAS=software` obriga a variante QWidget mesmo havendo contexto GPU."""
        with patch.dict(os.environ, {"OPENPIXSTUDIO_CANVAS": "software"}, clear=False):
            self.assertFalse(gpu_available())
            canvas = make_canvas(object())
        try:
            self.assertIsInstance(canvas, Canvas)
            self.assertFalse(canvas.gpu)
        finally:
            canvas.deleteLater()
        APP.processEvents()

    def test_offscreen_has_no_gpu(self):
        """Em offscreen/minimal não há contexto GL: `gpu_available()` é falso e as duas
        variantes herdam `CanvasBase` (mesmo `paint_canvas`)."""
        self.assertTrue(callable(make_canvas))
        self.assertTrue(issubclass(Canvas, CanvasBase))
        self.assertTrue(issubclass(CanvasGL, CanvasBase))
        if QApplication.instance().platformName() in OFF_PLATFORMS:
            self.assertFalse(gpu_available())

    def test_gpu_canvas_tiles_large_document(self):
        """20000 x 64 px (> textura comum de 16384) passa pelo desenho em blocos."""
        platform = QApplication.instance().platformName()
        if not gpu_available() or platform in OFF_PLATFORMS:
            self.skipTest(f"sem contexto GPU nesta plataforma ({platform})")
        engine = Engine()
        window = Window(engine, restore=False)
        try:
            window.resize(1000, 700)
            window.show()
            APP.processEvents()
            engine.call("new", 20000, 64, 1)
            engine.call("color", 0, 200, 40, 30)
            engine.call("command", CMD["FILL_FG"])
            window.refresh()
            window.run(CMD["ZOOM_FIT"])
            APP.processEvents()
            QTest.qWait(120)
            canvas = window.canvas
            self.assertIsInstance(canvas, CanvasGL)
            frame = canvas.grabFramebuffer()
            self.assertFalse(frame.isNull())
            d = engine.state()["doc"]
            ratio = canvas.devicePixelRatioF()
            lx = d["x"] + 20 + d["w"] * 0.5 * d["zoom"]
            ly = d["y"] + 20 + d["h"] * 0.5 * d["zoom"]
            color = QColor(frame.pixel(round(lx * ratio), round(ly * ratio)))
            self.assertLessEqual(abs(color.red() - 200), 12)
            self.assertLessEqual(abs(color.green() - 40), 12)
            self.assertLessEqual(abs(color.blue() - 30), 12)
        finally:
            window.hide()
            window.deleteLater()
            APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
            APP.processEvents()
            engine.close()

    def test_gpu_canvas_paints_document(self):
        """Com contexto OpenGL 2.0+ a variante GPU pinta o documento: o quadro copiado
        mostra a cor preenchida no ponto esperado."""
        platform = QApplication.instance().platformName()
        if not gpu_available() or platform in OFF_PLATFORMS:
            self.skipTest(f"sem contexto GPU nesta plataforma ({platform})")
        engine = Engine()
        window = Window(engine, restore=False)
        try:
            window.resize(1000, 700)
            window.show()
            APP.processEvents()
            engine.call("new", 64, 48, 1)
            engine.call("color", 0, 220, 60, 40)
            engine.call("command", CMD["FILL_FG"])
            window.refresh()
            APP.processEvents()
            QTest.qWait(80)  # deixa a exposição e a pintura do QOpenGLWidget acontecerem
            self.assertIsInstance(window.canvas, CanvasGL)
            self.assertTrue(window.canvas.gpu)
            framebuffer = window.canvas.grabFramebuffer()
            self.assertFalse(framebuffer.isNull())
            self.assertGreater(framebuffer.width(), 0)
            self.assertGreater(framebuffer.height(), 0)
            qimage = framebuffer
            d = engine.state()["doc"]
            lx = d["x"] + 20 + d["w"] * 0.25 * d["zoom"]
            ly = d["y"] + 20 + d["h"] * 0.25 * d["zoom"]
            ratio = window.canvas.devicePixelRatioF()
            px, py = round(lx * ratio), round(ly * ratio)
            color = QColor(qimage.pixel(px, py))
            self.assertLessEqual(abs(color.red() - 220), 6)
            self.assertLessEqual(abs(color.green() - 60), 6)
            self.assertLessEqual(abs(color.blue() - 40), 6)
        finally:
            window.hide()
            window.deleteLater()
            APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
            APP.processEvents()
            engine.close()


if __name__ == "__main__":
    unittest.main()
