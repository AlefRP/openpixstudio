"""Actual Qt handle gestures and native preview/history contract."""

import ctypes as C
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from PySide6.QtCore import QPoint, Qt
from PySide6.QtGui import QFontDatabase
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QFileDialog, QMessageBox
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


class VisualTransform(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.resize(1000, 700)
        self.window.show()
        APP.processEvents()
        self.engine.call("new", 128, 96, 1)
        self.engine.call("color", 0, 220, 60, 40)
        self.engine.call("command", CMD["FILL_FG"])
        self.window.refresh()
        APP.processEvents()
        self.canvas = self.window.canvas
        self.transform = self.canvas.transform

    def tearDown(self):
        self.transform.cancel()
        self.window.hide()
        self.window.deleteLater()
        APP.processEvents()
        self.engine.close()

    def pixels(self):
        doc = self.engine.state()["doc"]
        return C.string_at(self.engine.call("pixels"), doc["w"] * doc["h"] * 4)

    def begin(self):
        QTest.keyClick(self.canvas, Qt.Key.Key_T, Qt.KeyboardModifier.ControlModifier)
        APP.processEvents()
        self.assertTrue(self.transform.active)

    def drag(self, index, delta):
        start = self.transform.handles()[index].toPoint()
        end = start + delta
        QTest.mousePress(self.canvas, Qt.MouseButton.LeftButton, pos=start)
        QTest.mouseMove(self.canvas, end)
        QTest.mouseRelease(self.canvas, Qt.MouseButton.LeftButton, pos=end)

    def test_resize_cancel_then_commit_one_history_state(self):
        original = self.pixels()
        count = len(self.engine.state()["doc"]["history"])
        self.begin()
        self.drag(4, QPoint(-30, -24))
        self.assertLess(self.transform.sx, 1)
        self.assertEqual(self.pixels(), original)
        self.assertEqual(len(self.engine.state()["doc"]["history"]), count)
        QTest.keyClick(self.canvas, Qt.Key.Key_Escape)
        self.assertFalse(self.transform.active)
        self.assertEqual(self.pixels(), original)
        self.begin()
        self.drag(4, QPoint(-30, -24))
        preview = bytes(self.transform.preview.constBits())
        QTest.keyClick(self.canvas, Qt.Key.Key_Return)
        self.assertFalse(self.transform.active)
        self.assertEqual(len(self.engine.state()["doc"]["history"]), count + 1)
        self.assertEqual(self.pixels(), preview)
        self.window.run(CMD["UNDO"])
        self.assertEqual(self.pixels(), original)
        self.window.run(CMD["REDO"])
        self.assertEqual(self.pixels(), preview)

    def test_rotation_move_and_document_switch(self):
        self.begin()
        self.drag(8, QPoint(45, 15))
        self.assertGreater(abs(self.transform.angle), 10)
        before = self.pixels()
        center = self.transform.screen_point(self.transform.center()).toPoint()
        QTest.mousePress(self.canvas, Qt.MouseButton.LeftButton, pos=center)
        QTest.mouseMove(self.canvas, center + QPoint(20, 10))
        QTest.mouseRelease(self.canvas, Qt.MouseButton.LeftButton, pos=center + QPoint(20, 10))
        self.assertGreater(self.transform.dx, 0)
        self.assertEqual(self.pixels(), before)
        self.engine.call("new", 64, 64, 1)
        self.window.refresh()
        self.assertFalse(self.transform.active)

    def test_external_edit_cancels_and_lock_denies(self):
        self.begin()
        self.engine.call("command", CMD["LAYER_NEW"])
        self.window.refresh()
        self.assertFalse(self.transform.active)
        index = self.engine.state()["doc"]["active"]
        self.engine.call("layer", index, 2, 1, None)
        self.window.refresh()
        self.assertFalse(self.transform.begin())
        self.assertFalse(self.window.actions["layer.transform"].isEnabled())

    def test_save_resolves_pending_transform(self):
        self.begin()
        self.drag(4, QPoint(-20, -20))
        preview = bytes(self.transform.preview.constBits())
        with patch.object(QMessageBox, "question", return_value=QMessageBox.StandardButton.Cancel):
            self.assertFalse(self.window.save_document())
        self.assertTrue(self.transform.active)
        with tempfile.TemporaryDirectory(prefix="alpha-transform-") as directory:
            path = str(Path(directory) / "transform.opx")
            with patch.object(QMessageBox, "question", return_value=QMessageBox.StandardButton.Apply), \
                 patch.object(QFileDialog, "getSaveFileName", return_value=(path, "Projeto (*.opx)")):
                self.assertTrue(self.window.save_document())
            self.assertFalse(self.transform.active)
            self.assertEqual(self.pixels(), preview)
            self.assertEqual(self.engine.call("open", path), 1)
            self.assertEqual(self.pixels(), preview)


if __name__ == "__main__":
    unittest.main(verbosity=2)
