"""Documento acima da textura OpenGL comum (20000 x 64): tela, .opx e reabertura."""

import ctypes as C
import os
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from PySide6.QtCore import QEvent
from PySide6.QtGui import QFontDatabase
from PySide6.QtWidgets import QApplication

from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.native import CMD, Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")
if not QFontDatabase.families():
    QFontDatabase.addApplicationFont("C:/Windows/Fonts/segoeui.ttf")


class LargeDocumentCanvas(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.resize(1000, 700)
        self.window.show()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    def test_wide_document_paints_saves_and_reopens(self):
        w, h = 20000, 64
        self.engine.call("new", w, h, 1)
        self.engine.call("color", 0, 200, 40, 30)
        self.engine.call("command", CMD["FILL_FG"])
        self.window.refresh()
        APP.processEvents()
        doc = self.engine.state()["doc"]
        self.assertEqual((doc["w"], doc["h"]), (w, h))
        image = self.window.canvas.image
        self.assertEqual((image.width(), image.height()), (w, h))
        color = image.pixelColor(w - 1, h // 2)
        self.assertEqual((color.red(), color.green(), color.blue()), (200, 40, 30))
        self.assertFalse(self.window.canvas.grab().isNull())

        with tempfile.TemporaryDirectory(prefix="openpixstudio-wide-") as directory:
            path = str(Path(directory) / "largo.opx")
            self.assertEqual(self.engine.call("save", path, 0), 1)
            self.engine.call("close", 0, 1)
            self.assertEqual(self.engine.call("open", path), 1)
            self.window.refresh()
            APP.processEvents()
            self.assertEqual(self.engine.state()["doc"]["w"], w)
            reopened = self.window.canvas.image
            self.assertEqual((reopened.width(), reopened.height()), (w, h))
            color = reopened.pixelColor(w - 1, h // 2)
            self.assertEqual((color.red(), color.green(), color.blue()), (200, 40, 30))


if __name__ == "__main__":
    unittest.main()
