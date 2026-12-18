"""Group/adjustment flows through Qt, including persistence and cancellation."""

import ctypes as C
import os
from pathlib import Path
import sys
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QTimer
from PySide6.QtGui import QFontDatabase
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QDialog, QSpinBox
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


class StructuredLayers(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.engine.call("new", 32, 24, 0)
        self.engine.call("color", 0, 70, 100, 130)
        self.engine.call("command", CMD["FILL_FG"])
        self.window.refresh()
        self.window.show()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        APP.processEvents()
        self.engine.close()

    def pixels(self):
        d = self.engine.state()["doc"]
        return C.string_at(self.engine.call("pixels"), d["w"] * d["h"] * 4)

    def drive_adjustment(self, key, accept, value=None):
        errors = []
        def interact():
            dialog = APP.activeModalWidget()
            try:
                self.assertIsInstance(dialog, QDialog)
                if value is not None:
                    dialog.findChildren(QSpinBox)[0].setValue(value)
                    QTest.qWait(80)
                dialog.accept() if accept else dialog.reject()
            except Exception as error:
                errors.append(error)
                if dialog:
                    dialog.reject()
        QTimer.singleShot(0, interact)
        self.window.actions[key].trigger()
        self.assertFalse(errors, errors)

    def test_group_hierarchy_collapse_undo_and_lock(self):
        before = self.pixels()
        self.window.actions["group.create"].trigger()
        d = self.engine.state()["doc"]
        group = d["active"]
        group_id = d["layers"][group]["id"]
        child = next(i for i, layer in enumerate(d["layers"]) if layer["parent_id"] == group_id)
        self.assertEqual(before, self.pixels())
        self.assertEqual(self.window.layers.count(), 2)
        self.window.studio.toggle_group(group)
        self.assertEqual(self.window.layers.count(), 1)
        self.window.studio.toggle_group(group)
        self.assertEqual(self.window.layers.count(), 2)
        self.engine.call("layer", group, 2, 1, None)
        self.window.select_layer_index(child)
        self.assertFalse(self.window.actions["group.create"].isEnabled())
        self.assertFalse(self.window.actions["layer.transform"].isEnabled())
        self.assertEqual(before, self.pixels())
        self.window.run(CMD["UNDO"])
        self.window.run(CMD["UNDO"])
        self.assertEqual(len(self.engine.state()["doc"]["layers"]), 1)
        self.window.run(CMD["REDO"])
        self.assertEqual(len(self.engine.state()["doc"]["layers"]), 2)

    def test_adjustment_cancel_commit_reedit_and_project(self):
        before = self.pixels()
        history = self.engine.state()["doc"]["history"]
        self.drive_adjustment("adjustment.new.brightness_contrast", False, 50)
        self.assertEqual(before, self.pixels())
        self.assertEqual(history, self.engine.state()["doc"]["history"])
        self.assertEqual(len(self.engine.state()["doc"]["layers"]), 1)
        self.drive_adjustment("adjustment.new.brightness_contrast", True, 50)
        adjusted = self.pixels()
        self.assertNotEqual(before, adjusted)
        d = self.engine.state()["doc"]
        self.assertEqual(d["layers"][d["active"]]["kind"], 2)
        self.assertEqual(len(d["history"]), len(history) + 1)
        self.drive_adjustment("adjustment.edit", False, -50)
        self.assertEqual(adjusted, self.pixels())
        self.drive_adjustment("adjustment.edit", True, -50)
        edited = self.pixels()
        self.assertNotEqual(edited, adjusted)
        self.window.run(CMD["UNDO"])
        self.assertEqual(adjusted, self.pixels())
        self.window.run(CMD["REDO"])
        self.assertEqual(edited, self.pixels())
        with tempfile.TemporaryDirectory(prefix="open-pix-studio-layers-") as folder:
            path = str(Path(folder) / "ajustes e grupos.opx")
            self.assertEqual(self.engine.call("save", path, 0), 1)
            self.engine.call("close", 0, 1)
            self.assertEqual(self.engine.call("open", path), 1)
            self.assertEqual(edited, self.pixels())
            self.window.refresh()
            self.assertTrue(self.window.actions["adjustment.edit"].isEnabled())

    def test_structure_controls_fit_small_windows_both_themes(self):
        for light in (False, True):
            self.window.set_theme(light)
            for size in ((640, 480), (800, 500)):
                self.window.resize(*size)
                APP.processEvents()
                self.assertEqual(self.window.size().toTuple(), size)
                layout = self.window.studio.layer_footer
                for i in range(layout.count()):
                    widget = layout.itemAt(i).widget()
                    if widget is not None:
                        self.assertTrue(widget.isVisible())
                        self.assertTrue(widget.parentWidget().rect().contains(widget.geometry()))


if __name__ == "__main__":
    unittest.main(verbosity=2)
