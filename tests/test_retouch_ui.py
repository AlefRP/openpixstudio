"""Leva 3 pela interface real e pela fronteira Python/C (especificacao/18).

Barra de opções das ferramentas de retoque e recuperação, painel da ponta,
pressão da caneta e os gestos de superexposição, recuperação e correção.
"""

import ctypes as C
import math
import os
from pathlib import Path
import sys
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent, QPoint, QPointF, Qt
from PySide6.QtGui import QInputDevice, QMouseEvent, QPointingDevice, QTabletEvent
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QCheckBox, QComboBox, QSpinBox
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.native import (
    CMD,
    TOOL_BLUR,
    TOOL_BURN,
    TOOL_DODGE,
    TOOL_HEAL,
    TOOL_PATCH,
    TOOL_SHARPEN,
    TOOL_SMUDGE,
    TOOL_SPONGE,
    TOOL_SPOT_HEAL,
    TOOLS,
    Engine,
)
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")

GRAY = (128, 128, 128)
TIP_KEYS = ("tip", "angle", "roundness", "smoothing", "pressure_size", "min_size", "pressure_opacity")


class RetouchUI(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.show()
        self.engine.call("new", 60, 40, 0)
        self.window.refresh()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    # ---- utilidades ----

    def doc(self):
        return self.engine.state()["doc"]

    def pixel(self, x, y):
        d = self.doc()
        data = C.string_at(self.engine.call("pixels"), d["w"] * d["h"] * 4)
        i = (y * d["w"] + x) * 4
        return tuple(data[i:i + 4])

    def screen(self, x, y):
        """Ponto do documento em coordenadas do canvas (réguas de 20 px)."""
        d = self.doc()
        return QPoint(round(d["x"] + 20 + (x + 0.5) * d["zoom"]), round(d["y"] + 20 + (y + 0.5) * d["zoom"]))

    def drag(self, points, modifier=Qt.KeyboardModifier.NoModifier):
        canvas = self.window.canvas
        first = self.screen(*points[0])
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, modifier, first)
        for x, y in points[1:]:
            QTest.mouseMove(canvas, self.screen(x, y))
        last = self.screen(*points[-1])
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, modifier, last)
        self.window.refresh()

    def gray_with_spot(self):
        """Fundo cinza com uma mancha escura de ~5 px em (15, 20)."""
        self.engine.call("color", 0, *GRAY)
        self.window.run(CMD["FILL_FG"])
        self.window.choose_tool(7)
        self.engine.call("color", 0, 10, 10, 10)
        self.window.set_setting("size", 5)
        self.window.set_setting("hardness", 1)
        self.drag([(15, 20), (15, 20)])
        self.assertLess(self.pixel(15, 20)[0], 40)
        self.history = len(self.doc()["history"])

    def assertGray(self, x, y, tolerance=14):
        r, g, b, _ = self.pixel(x, y)
        for value in (r, g, b):
            self.assertLessEqual(abs(value - GRAY[0]), tolerance, (x, y, self.pixel(x, y)))

    # ---- barra de opções ----

    def test_options_bar_per_tool(self):
        options = self.window.options
        expected = {
            TOOL_DODGE: ("size", "hardness", "opacity", "range"),
            TOOL_BURN: ("size", "hardness", "opacity", "range"),
            TOOL_SPONGE: ("size", "hardness", "opacity", "saturate"),
            TOOL_BLUR: ("size", "hardness", "opacity"),
            TOOL_SHARPEN: ("size", "hardness", "opacity"),
            TOOL_SMUDGE: ("size", "hardness", "opacity", "finger"),
            TOOL_SPOT_HEAL: ("size", "hardness"),
            TOOL_HEAL: ("size", "hardness"),
        }
        for tool, keys in expected.items():
            self.window.choose_tool(tool)
            APP.processEvents()
            self.assertEqual(self.engine.state()["tool"], tool)
            controls = set(options.controls)
            self.assertEqual(controls, set(keys) | set(TIP_KEYS), TOOLS[tool][0])
            self.assertEqual(len(options.panels), 1)
        # a força do retoque tem o nome da ferramenta, não "Opacidade"
        self.window.choose_tool(TOOL_DODGE)
        self.assertEqual(options.controls["opacity"][0].accessibleName(), "Exposição")
        self.window.choose_tool(TOOL_SPONGE)
        self.assertEqual(options.controls["opacity"][0].accessibleName(), "Fluxo")
        self.window.choose_tool(TOOL_PATCH)
        self.assertEqual(options.controls, {})
        self.assertEqual(options.panels, [])
        self.window.choose_tool(7)  # o pincel ganhou o painel e mantém fluxo e espaçamento
        self.assertTrue({"flow", "spacing", *TIP_KEYS} <= set(options.controls))

    def test_retouch_choices_reach_the_engine(self):
        options = self.window.options
        self.window.choose_tool(TOOL_BURN)
        combo = options.controls["range"][0]
        self.assertIsInstance(combo, QComboBox)
        self.assertEqual(combo.currentText(), "Meios-tons")
        combo.setCurrentIndex(2)
        self.assertEqual(self.engine.state()["settings"]["range"], 2)
        self.window.choose_tool(TOOL_SPONGE)
        options.controls["saturate"][0].setCurrentIndex(1)
        self.assertEqual(self.engine.state()["settings"]["saturate"], 1)
        self.window.choose_tool(TOOL_SMUDGE)
        finger = options.controls["finger"][0]
        self.assertIsInstance(finger, QCheckBox)
        finger.setChecked(True)
        self.assertEqual(self.engine.state()["settings"]["finger"], 1)

    def test_tip_panel_edits_the_active_brush(self):
        options = self.window.options
        self.window.choose_tool(7)
        panel = options.panels[0]
        button = panel.parentWidget()
        self.assertEqual(button.text(), "Ponta")
        button.click()
        APP.processEvents()
        self.assertTrue(panel.isVisible())
        self.assertGreaterEqual(panel.y(), button.mapToGlobal(QPoint(0, button.height())).y())
        angle = options.controls["angle"][0]
        self.assertIs(angle.window(), panel)  # o campo mora no painel, não na barra
        angle.setValue(45)
        options.controls["roundness"][0].setValue(30)
        options.controls["smoothing"][0].setValue(50)
        settings = self.engine.state()["settings"]
        self.assertAlmostEqual(settings["angle"], 45, places=4)
        self.assertAlmostEqual(settings["roundness"], 0.3, places=4)
        self.assertAlmostEqual(settings["smoothing"], 0.5, places=4)
        min_size = options.controls["min_size"][0]
        self.assertFalse(min_size.isEnabled())  # sem pressão no tamanho, o mínimo não vale
        options.controls["pressure_size"][0].setChecked(True)
        self.window.refresh()
        self.assertTrue(min_size.isEnabled())
        self.assertEqual(self.engine.state()["settings"]["pressure_size"], 1)
        panel.hide()
        # cada ferramenta guarda a própria ponta
        self.window.choose_tool(TOOL_DODGE)
        self.assertAlmostEqual(self.engine.state()["settings"]["angle"], 0, places=4)
        self.assertIsInstance(options.controls["angle"][0], QSpinBox)

    # ---- gestos ----

    def test_dodge_stroke_is_one_undoable_state(self):
        self.engine.call("color", 0, *GRAY)
        self.window.run(CMD["FILL_FG"])
        history = len(self.doc()["history"])
        before = self.pixel(30, 20)
        self.window.choose_tool(TOOL_DODGE)
        self.window.set_setting("size", 20)
        self.drag([(20, 20), (30, 20), (40, 20)])
        after = self.pixel(30, 20)
        self.assertGreater(after[0], before[0] + 10)
        self.assertEqual(len(self.doc()["history"]), history + 1)
        self.assertEqual(self.doc()["history"][-1], "Superexposição")
        self.window.run(CMD["UNDO"])
        self.assertEqual(self.pixel(30, 20), before)

    def test_spot_heal_removes_a_spot(self):
        self.gray_with_spot()
        self.window.choose_tool(TOOL_SPOT_HEAL)
        self.window.set_setting("size", 12)
        self.drag([(14, 20), (16, 20)])
        self.assertGray(15, 20)
        self.assertEqual(len(self.doc()["history"]), self.history + 1)
        self.assertEqual(self.doc()["history"][-1], TOOLS[TOOL_SPOT_HEAL][0])

    def test_heal_brush_uses_alt_click_source(self):
        self.gray_with_spot()
        self.window.choose_tool(TOOL_HEAL)
        self.window.set_setting("size", 12)
        self.drag([(15, 20), (15, 20)])  # sem origem: só avisa
        self.assertEqual(len(self.doc()["history"]), self.history)
        self.assertIn("Alt+clique", self.engine.state()["status"])
        self.drag([(40, 20), (40, 20)], Qt.KeyboardModifier.AltModifier)
        self.drag([(14, 20), (16, 20)])
        self.assertGray(15, 20)
        self.assertEqual(len(self.doc()["history"]), self.history + 1)

    def test_patch_moves_selection_to_good_area(self):
        self.gray_with_spot()
        self.window.choose_tool(1)
        self.engine.call("setting", "snap", 0.0)
        self.drag([(10, 15), (21, 26)])
        self.assertTrue(self.doc()["selection"])
        self.window.choose_tool(TOOL_PATCH)
        self.drag([(15, 20), (30, 20), (42, 20)])
        self.assertGray(15, 20)
        self.assertEqual(self.doc()["history"][-1], TOOLS[TOOL_PATCH][0])
        self.window.run(CMD["UNDO"])
        self.assertLess(self.pixel(15, 20)[0], 40)

    # ---- pressão da caneta ----

    def stylus(self):
        return QPointingDevice(
            "caneta de teste", 7001, QInputDevice.DeviceType.Stylus, QPointingDevice.PointerType.Pen,
            QInputDevice.Capability.Position | QInputDevice.Capability.Pressure, 1, 2,
        )

    def pen_stroke(self, device, pressure, points):
        canvas = self.window.canvas
        for kind, (x, y) in zip(
            (QEvent.Type.TabletPress,) + (QEvent.Type.TabletMove,) * (len(points) - 2) + (QEvent.Type.TabletRelease,),
            points,
        ):
            pos = QPointF(self.screen(x, y))
            tablet = QTabletEvent(
                kind, device, pos, canvas.mapToGlobal(pos), pressure, 0, 0, 0, 0, 0,
                Qt.KeyboardModifier.NoModifier, Qt.MouseButton.LeftButton,
                Qt.MouseButton.NoButton if kind == QEvent.Type.TabletRelease else Qt.MouseButton.LeftButton,
            )
            QApplication.sendEvent(canvas, tablet)
            self.assertFalse(tablet.isAccepted())  # o Qt gera o evento de mouse equivalente
            mouse_type = {
                QEvent.Type.TabletPress: QEvent.Type.MouseButtonPress,
                QEvent.Type.TabletMove: QEvent.Type.MouseMove,
                QEvent.Type.TabletRelease: QEvent.Type.MouseButtonRelease,
            }[kind]
            mouse = QMouseEvent(
                mouse_type, pos, canvas.mapToGlobal(pos),
                Qt.MouseButton.NoButton if kind == QEvent.Type.TabletMove else Qt.MouseButton.LeftButton,
                Qt.MouseButton.NoButton if kind == QEvent.Type.TabletRelease else Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.NoModifier, device,
            )
            QApplication.sendEvent(canvas, mouse)
        self.window.refresh()

    def painted(self):
        d = self.doc()
        data = C.string_at(self.engine.call("pixels"), d["w"] * d["h"] * 4)
        return sum(1 for i in range(0, len(data), 4) if data[i] < 128)

    def test_pen_pressure_controls_brush_size(self):
        self.window.choose_tool(7)
        self.engine.call("color", 0, 0, 0, 0)
        self.window.set_setting("size", 16)
        self.window.set_setting("hardness", 1)
        self.window.set_setting("pressure_size", 1)
        self.window.set_setting("min_size", 0)
        device = self.stylus()
        self.pen_stroke(device, 0.25, [(10, 10), (30, 10), (50, 10)])
        light = self.painted()
        self.window.run(CMD["UNDO"])
        self.assertEqual(self.painted(), 0)
        self.pen_stroke(device, 1.0, [(10, 10), (30, 10), (50, 10)])
        full = self.painted()
        self.assertGreater(light, 0)
        self.assertGreater(full, light * 2)  # largura proporcional à pressão
        # o mouse comum desenha com pressão 1 mesmo depois de usar a caneta
        mouse = QMouseEvent(
            QEvent.Type.MouseMove, QPointF(5, 5), QPointF(5, 5), Qt.MouseButton.NoButton,
            Qt.MouseButton.NoButton, Qt.KeyboardModifier.NoModifier,
        )
        self.assertEqual(self.window.canvas.pressure(mouse), 1.0)

    def test_pressure_boundary_ignores_bad_values(self):
        self.window.choose_tool(7)
        for bad in (math.nan, math.inf, -1.0, 2.0):
            self.engine.call("pointer_pressure", 0, 30.0, 20.0, 0, 0, bad)
            self.engine.call("pointer_pressure", 2, 30.0, 20.0, 0, 0, bad)
            self.engine.call("pointer_pressure", 0, bad, 20.0, 0, 0, 0.5)
            self.engine.call("pointer_pressure", 2, bad, 20.0, 0, 0, 0.5)
            for key in TIP_KEYS + ("range", "saturate", "finger"):
                self.engine.call("setting", key, bad)
            settings = self.engine.state()["settings"]
            for key in TIP_KEYS:
                self.assertTrue(math.isfinite(settings[key]), key)
            self.assertTrue(-180 <= settings["angle"] <= 180)
            self.assertTrue(0 < settings["roundness"] <= 1)


if __name__ == "__main__":
    unittest.main()
