"""First-batch workflows through real Qt actions, dialogs and native buffers."""

import ctypes as C
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent, QMimeData, QPoint, Qt, QTimer
from PySide6.QtGui import QColor, QImage
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QDialog, QMessageBox
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.dialogs.basic_editing import ColorRangeDialog, FillDialog, TrimDialog
from ui.native import CMD, Engine, TOOL_POLYGON_LASSO
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")


class BasicEditingUI(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.saved_clipboard = QMimeData()
        mime = APP.clipboard().mimeData()
        if mime:
            for format_name in mime.formats():
                cls.saved_clipboard.setData(format_name, mime.data(format_name))

    @classmethod
    def tearDownClass(cls):
        # The offscreen clipboard is private. Qt's offscreen backend crashes on
        # shutdown with Python-owned QMimeData still installed (Windows).
        if APP.platformName() == "offscreen":
            APP.clipboard().clear()
        else:
            APP.clipboard().setMimeData(cls.saved_clipboard)

    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.engine.call("new", 32, 24, 1)
        self.window.refresh()
        self.window.show()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    def pixels(self):
        doc = self.engine.state()["doc"]
        return C.string_at(self.engine.call("pixels"), doc["w"] * doc["h"] * 4)

    def history(self):
        return self.engine.state()["doc"]["history"]

    def point(self, x, y):
        doc = self.engine.state()["doc"]
        return QPoint(round(20 + doc["x"] + x * doc["zoom"]), round(20 + doc["y"] + y * doc["zoom"]))

    def drive_dialog(self, action, dialog_type, configure=lambda d: None, accept=True):
        errors = []

        def interact():
            widget = APP.activeModalWidget()
            try:
                self.assertIsInstance(widget, dialog_type)
                configure(widget)
                widget.accept() if accept else widget.reject()
            except Exception as error:
                errors.append(error)
                if widget:
                    widget.reject()

        QTimer.singleShot(0, interact)
        self.window.actions[action].trigger()
        self.assertFalse(errors, errors)

    def external_image(self, width=4, height=3, color=(90, 140, 200, 128)):
        image = QImage(width, height, QImage.Format.Format_RGBA8888)
        image.fill(QColor(*color))
        APP.clipboard().setImage(image)
        APP.processEvents()
        return image

    def test_external_clipboard_alpha_position_and_no_stale_paste(self):
        image = self.external_image()
        self.assertTrue(self.window.actions[CMD["PASTE"]].isEnabled())
        before = len(self.history())
        QTest.keyClick(self.window.canvas, Qt.Key.Key_V, Qt.KeyboardModifier.ControlModifier)
        doc = self.engine.state()["doc"]
        layer = doc["layers"][doc["active"]]
        self.assertEqual((layer["x"], layer["y"], layer["w"], layer["h"]), (14, 10, 4, 3))
        self.assertEqual(len(self.history()), before + 1)
        self.assertEqual(self.pixels()[(10 * 32 + 14) * 4:(10 * 32 + 14) * 4 + 4], bytes((90, 140, 200, 128)))
        self.window.run(CMD["UNDO"])
        self.window.run(CMD["REDO"])
        self.window.run(CMD["COPY"])
        self.assertEqual(APP.clipboard().image().pixelColor(14, 10), image.pixelColor(0, 0))
        APP.clipboard().setText("texto mais recente")
        history = self.history()
        self.assertFalse(self.window.actions[CMD["PASTE"]].isEnabled())
        self.window.run(CMD["PASTE"])
        self.assertEqual(history, self.history())

    def test_paste_without_document_and_copy_merged(self):
        self.engine.call("close", 0, 1)
        self.window.refresh()
        self.external_image(5, 7, (10, 20, 30, 255))
        self.window.run(CMD["PASTE"])
        doc = self.engine.state()["doc"]
        self.assertEqual((doc["w"], doc["h"]), (5, 7))
        self.window.run(CMD["LAYER_NEW"])
        self.engine.call("color", 0, 220, 40, 60)
        self.window.run(CMD["FILL_FG"])
        self.window.actions["edit.copy_merged"].trigger()
        self.assertEqual(APP.clipboard().image().pixelColor(0, 0), QColor(220, 40, 60))

    def test_fill_cancel_commit_undo_and_inherited_lock(self):
        before, history = self.pixels(), self.history()
        self.drive_dialog("edit.fill", FillDialog, lambda d: d.opacity.setValue(50), accept=False)
        self.assertEqual((before, history), (self.pixels(), self.history()))
        self.drive_dialog("edit.fill", FillDialog, lambda d: d.opacity.setValue(50))
        self.assertEqual(len(self.history()), len(history) + 1)
        self.assertEqual(self.pixels()[3], 128)
        self.window.run(CMD["UNDO"])
        self.assertEqual(before, self.pixels())
        self.window.run(CMD["REDO"])
        self.window.actions["group.create"].trigger()
        doc = self.engine.state()["doc"]
        group = doc["active"]
        child = next(i for i, layer in enumerate(doc["layers"]) if layer["parent_id"])
        self.engine.call("layer", group, 2, 1, None)
        self.window.select_layer_index(child)
        self.assertFalse(self.window.actions["edit.fill"].isEnabled())
        self.assertFalse(self.window.actions[CMD["CUT"]].isEnabled())
        self.assertFalse(self.window.actions["layer.align_left"].isEnabled())

    def test_stroke_selection_and_reselect(self):
        self.window.run(CMD["SELECT_ALL"])
        self.assertTrue(self.window.actions["edit.stroke"].isEnabled())
        history = len(self.history())
        self.drive_dialog("edit.stroke", FillDialog, lambda d: d.width.setValue(1))
        self.assertEqual(len(self.history()), history + 1)
        rgba = self.pixels()
        self.assertEqual(rgba[3], 255)
        self.assertEqual(rgba[(12 * 32 + 16) * 4 + 3], 0)
        self.window.run(CMD["DESELECT"])
        self.assertFalse(self.window.actions["edit.stroke"].isEnabled())
        self.assertTrue(self.window.actions["selection.reselect"].isEnabled())
        self.window.actions["selection.reselect"].trigger()
        self.assertTrue(self.engine.state()["doc"]["selection"])
        self.assertFalse(self.window.actions["selection.reselect"].isEnabled())

    def test_color_range_preview_is_read_only_then_commit(self):
        self.engine.call("color", 0, 80, 120, 160)
        self.window.run(CMD["FILL_FG"])
        history, pixels = self.history(), self.pixels()

        def preview(dialog):
            dialog.fuzziness.setValue(0)
            self.assertFalse(dialog.preview.pixmap().isNull())
            self.assertEqual(dialog.preview.pixmap().toImage().pixelColor(0, 0), QColor(255, 255, 255))
            self.assertEqual(self.history(), history)

        self.drive_dialog("selection.color_range", ColorRangeDialog, preview, accept=False)
        self.assertEqual((history, pixels), (self.history(), self.pixels()))
        self.drive_dialog("selection.color_range", ColorRangeDialog, preview)
        self.assertTrue(self.engine.state()["doc"]["selection"])
        self.assertEqual(len(self.history()), len(history) + 1)

    def test_align_trim_reveal_dialogs_and_undo(self):
        self.external_image()
        self.window.run(CMD["PASTE"])
        self.window.actions["layer.align_left"].trigger()
        layer = self.engine.state()["doc"]["layers"][-1]
        self.assertEqual(layer["x"], 0)
        before = self.engine.state()["doc"]
        self.drive_dialog("image.trim", TrimDialog, accept=False)
        self.assertEqual(before, self.engine.state()["doc"])
        self.drive_dialog("image.trim", TrimDialog)
        doc = self.engine.state()["doc"]
        self.assertEqual((doc["w"], doc["h"]), (4, 3))
        self.engine.call("transform", 1.0, 1.0, 0.0, -2, 0)
        self.window.refresh()
        self.window.actions["image.reveal_all"].trigger()
        doc = self.engine.state()["doc"]
        self.assertEqual((doc["w"], doc["h"]), (6, 3))
        self.window.run(CMD["UNDO"])
        doc = self.engine.state()["doc"]
        self.assertEqual((doc["w"], doc["h"]), (4, 3))

    def test_histogram_updates_channel_source_and_document(self):
        self.engine.call("color", 0, 20, 60, 90)
        self.window.run(CMD["FILL_FG"])
        self.window.actions["view.histogram"].trigger()
        panel = self.window.view_aids.histogram
        panel.channel.setCurrentIndex(1)
        self.assertEqual(panel.plot.counts[20], 32 * 24)
        self.window.run(CMD["LAYER_NEW"])
        panel.source.setCurrentIndex(1)
        self.assertEqual(sum(panel.plot.counts), 0)
        panel.source.setCurrentIndex(0)
        self.assertEqual(panel.plot.counts[20], 32 * 24)
        self.engine.call("new", 3, 2, 1)
        self.window.refresh()
        self.assertEqual(sum(panel.plot.counts), 0)

    def test_grid_toggles_do_not_mutate_pixels_or_history(self):
        before = self.pixels(), self.history()
        self.window.actions["view.grid"].trigger()
        self.window.actions["view.pixel_grid"].trigger()
        self.assertTrue(self.window.canvas.show_grid)
        self.assertFalse(self.window.canvas.show_pixel_grid)
        self.assertEqual(before, (self.pixels(), self.history()))

    def test_polygon_double_click_confirm_and_escape_cancel(self):
        self.window.choose_tool(TOOL_POLYGON_LASSO)
        canvas = self.window.canvas
        history = len(self.history())
        for x, y in ((3, 3), (26, 3)):
            QTest.mouseClick(canvas, Qt.MouseButton.LeftButton, pos=self.point(x, y))
        QTest.mouseDClick(canvas, Qt.MouseButton.LeftButton, pos=self.point(16, 20))
        self.assertTrue(self.engine.state()["doc"]["selection"])
        self.assertEqual(len(self.history()), history + 1)
        before = self.history()
        QTest.mouseClick(canvas, Qt.MouseButton.LeftButton, pos=self.point(4, 4))
        QTest.keyClick(canvas, Qt.Key.Key_Escape)
        self.assertEqual(before, self.history())

    def test_clipboard_resolves_transform_and_cancel_preserves_it(self):
        self.window.run(CMD["FILL_FG"])
        self.window.actions["layer.transform"].trigger()
        transform = self.window.canvas.transform
        self.assertTrue(transform.active)
        with patch.object(QMessageBox, "question", return_value=QMessageBox.StandardButton.Cancel):
            self.window.actions["edit.copy_merged"].trigger()
        self.assertTrue(transform.active)
        with patch.object(QMessageBox, "question", return_value=QMessageBox.StandardButton.Discard):
            self.window.actions["edit.copy_merged"].trigger()
        self.assertFalse(transform.active)
        self.assertFalse(APP.clipboard().image().isNull())


if __name__ == "__main__":
    unittest.main()
