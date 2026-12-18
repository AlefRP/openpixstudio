"""Degradê com várias paradas e preenchimentos com padrão pela interface real (especificacao/19).

Editor de paradas (componente e diálogo da ferramenta), Editar > Preencher com
padrão, camada de preenchimento de padrão, gravação no .opx versão 5 e as
conferências da fronteira Python/C.
"""

import ctypes as C
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent, QPoint, QPointF, Qt
from PySide6.QtGui import QColor, QImage
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QDialog
from ui import native
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.components.gradient_editor import GradientBar, GradientEditor, PRESETS, sample
from ui.dialogs.basic_editing import FillDialog
from ui.dialogs.fill_layer import FillLayerDialog
from ui.dialogs.gradient import GradientDialog
from ui.native import CMD, Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")

RGB3 = [[0, 1, 0, 0, 1], [0.5, 0, 1, 0, 1], [1, 0, 0, 1, 1]]


class GradientPatternUI(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.show()
        self.engine.call("new", 60, 40, 0)
        self.window.refresh()
        self.engine.call("setting", "snap", 0.0)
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
        d = self.doc()
        return QPoint(round(d["x"] + 20 + (x + 0.5) * d["zoom"]), round(d["y"] + 20 + (y + 0.5) * d["zoom"]))

    def drag(self, start, end):
        canvas = self.window.canvas
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, self.screen(*start))
        QTest.mouseMove(canvas, self.screen((start[0] + end[0]) / 2, (start[1] + end[1]) / 2))
        QTest.mouseMove(canvas, self.screen(*end))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, self.screen(*end))
        self.window.refresh()

    def load_pattern(self, folder, name="Xadrez"):
        """Padrão 2 × 1 (vermelho, azul) carregado de um PNG, como a biblioteca faz."""
        image = QImage(2, 1, QImage.Format.Format_RGBA8888)
        image.setPixelColor(0, 0, QColor(255, 0, 0))
        image.setPixelColor(1, 0, QColor(0, 0, 255))
        path = str(Path(folder) / "padrao.png")
        self.assertTrue(image.save(path))
        index = self.engine.call("pattern_load", path, name)
        self.window.refresh()
        return index

    # ---- componente ----

    def test_gradient_bar_editing(self):
        bar = GradientBar([[1, 0, 0, 0, 1], [0, 1, 1, 1, 1]], light=False)  # fora de ordem: a barra ordena
        bar.resize(320, 50)
        self.assertEqual([stop[0] for stop in bar.stops], [0, 1])
        x = bar._x(0.5)
        QTest.mouseClick(bar, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, QPoint(round(x), 10))
        self.assertEqual(len(bar.stops), 3)
        self.assertEqual(bar.selected, 1)
        self.assertAlmostEqual(bar.stops[1][0], 0.5, delta=0.01)
        self.assertAlmostEqual(bar.stops[1][1], 0.5, delta=0.02)  # cor amostrada do ponto
        bar.update_current(position=0.9)
        self.assertEqual(bar.selected, 1)
        bar.update_current(position=0.95)  # passa da vizinha? não há; vai à ponta e a seleção acompanha
        bar.stops[0][0] = 0.2  # a primeira vai para 0,2 e a escolhida (0,95) volta para 0,1: troca de ordem
        bar.update_current(position=0.1)
        self.assertEqual(bar.selected, 0)
        self.assertAlmostEqual(bar.current()[1], 0.5, delta=0.02)
        self.assertTrue(bar.remove_current())
        self.assertEqual(len(bar.stops), 2)
        self.assertFalse(bar.remove_current())  # mínimo de duas
        for _ in range(20):
            bar.add_stop(0.3)
        self.assertEqual(len(bar.stops), 16)
        self.assertEqual(sample(RGB3, 0.25), [0.5, 0.5, 0, 1])

    def test_gradient_editor_fields_and_presets(self):
        editor = GradientEditor(RGB3, False, (10, 20, 30), (200, 210, 220))
        editor.bar.set_selected(1)
        editor.alpha.setValue(40)
        editor.position.setValue(70)
        stop = editor.stops()[1]
        self.assertAlmostEqual(stop[0], 0.7)
        self.assertAlmostEqual(stop[4], 0.4)
        self.assertEqual(len(editor.preset_buttons), len(PRESETS))
        editor.preset_buttons[0].click()  # frente → fundo, com as cores dadas
        self.assertEqual(len(editor.stops()), 2)
        self.assertAlmostEqual(editor.stops()[1][1], 200 / 255)
        editor.preset_buttons[3].click()
        self.assertEqual(len(editor.stops()), 6)
        self.assertTrue(editor.remove.isEnabled())

    # ---- ferramenta Degradê ----

    def test_tool_gradient_editor_paints_stops(self):
        self.window.choose_tool(11)
        button = self.window.options.gradient_button
        self.assertIsNotNone(button)
        self.assertFalse(button.icon().isNull())

        def accept(dialog):
            dialog.editor.set_stops(RGB3)
            return QDialog.DialogCode.Accepted

        with patch.object(GradientDialog, "exec", accept):
            button.click()
        stops = self.engine.state()["settings"]["gradient_stops"]
        self.assertEqual(len(stops), 3)
        self.assertFalse(self.window.options.controls["transparent"][0].isEnabled())
        self.assertAlmostEqual(stops[1][0], 0.5)
        history = len(self.doc()["history"])
        self.drag((0, 20), (59, 20))
        self.assertEqual(len(self.doc()["history"]), history + 1)
        self.assertGreater(self.pixel(0, 5)[0], 220)
        self.assertGreater(self.pixel(30, 5)[1], 200)
        self.assertGreater(self.pixel(59, 5)[2], 220)

        def use_default(dialog):
            dialog._use_default()
            return QDialog.DialogCode.Accepted

        with patch.object(GradientDialog, "exec", use_default):
            self.window.options.gradient_button.click()
        self.assertEqual(self.engine.state()["settings"]["gradient_stops"], [])
        self.assertTrue(self.window.options.controls["transparent"][0].isEnabled())

    def test_gradient_stops_boundary_checks(self):
        with self.assertRaises(ValueError):
            self.engine.gradient_stops([[0, 1, 0, 0, 1]])  # uma parada só
        with self.assertRaises(ValueError):
            self.engine.gradient_stops([[0, 1, 0, 0, 1]] * 17)
        self.assertFalse(self.engine.gradient_stops([[0.8, 1, 0, 0, 1], [0.2, 0, 0, 1, 1]]))  # fora de ordem
        self.assertFalse(self.engine.gradient_stops([[0, 2, 0, 0, 1], [1, 0, 0, 1, 1]]))  # cor fora de 0..1
        self.assertFalse(self.engine.gradient_stops([[0, float("nan"), 0, 0, 1], [1, 0, 0, 1, 1]]))
        self.assertEqual(self.engine.state()["settings"]["gradient_stops"], [])
        spec = self.engine.fill_default(native.FILL_GRADIENT)
        spec["stops"] = [[0, 1, 0, 0, 1]]
        with self.assertRaises(ValueError):
            self.engine.set_fill_layer(-1, spec)
        spec["stops"] = [[0.5, 1, 0, 0, 1], [0.1, 0, 0, 1, 1]]
        layers = len(self.doc()["layers"])
        self.assertFalse(self.engine.set_fill_layer(-1, spec))
        self.assertEqual(len(self.doc()["layers"]), layers)
        pattern = self.engine.fill_default(native.FILL_PATTERN)
        self.assertEqual(pattern["pattern_index"], -1)  # biblioteca vazia
        self.assertFalse(self.engine.set_fill_layer(-1, pattern))  # sem padrão não há camada
        self.assertFalse(self.engine.call("fill_pattern", 0, 1.0, 0, 0))

    # ---- padrões ----

    def test_fill_with_pattern_from_edit_menu(self):
        with tempfile.TemporaryDirectory() as folder:
            self.assertEqual(self.load_pattern(folder), 0)
        self.assertEqual(self.engine.state()["library"]["patterns"], ["Xadrez"])

        def choose_pattern(dialog):
            self.assertIsNotNone(dialog.content)
            dialog.content.setCurrentIndex(1)
            self.assertEqual(dialog.operation(), "fill_pattern")
            return QDialog.DialogCode.Accepted

        with patch.object(FillDialog, "exec", choose_pattern):
            self.window.actions["edit.fill"].trigger()
        self.assertEqual(self.pixel(0, 0)[:3], (255, 0, 0))
        self.assertEqual(self.pixel(1, 0)[:3], (0, 0, 255))
        self.assertEqual(self.pixel(42, 7)[:3], (255, 0, 0))
        self.window.run(CMD["UNDO"])
        self.assertEqual(self.pixel(1, 0)[:3], (255, 255, 255))

        def stroke_dialog(dialog):  # Contornar não oferece padrão
            self.assertIsNone(dialog.content)
            return QDialog.DialogCode.Rejected

        self.engine.call("command", CMD["SELECT_ALL"])
        self.window.refresh()
        with patch.object(FillDialog, "exec", stroke_dialog):
            self.window.actions["edit.stroke"].trigger()

    def test_pattern_fill_layer_and_project_v5(self):
        action = self.window.actions["fill.new_pattern"]
        self.window.refresh()
        self.assertFalse(action.isEnabled())
        with tempfile.TemporaryDirectory() as folder:
            self.load_pattern(folder)
            self.window.refresh()
            self.assertTrue(action.isEnabled())

            def accept(dialog):
                self.assertEqual(dialog.pattern.count(), 1)
                self.assertFalse(dialog.pattern.itemIcon(0).isNull())
                return QDialog.DialogCode.Accepted

            with patch.object(FillLayerDialog, "exec", accept):
                action.trigger()
            layer = self.doc()["layers"][-1]
            self.assertEqual(layer["kind"], native.KIND_FILL)
            self.assertEqual(layer["fill"]["kind"], native.FILL_PATTERN)
            self.assertEqual(layer["fill"]["pattern"], [2, 1])
            self.assertEqual(self.pixel(3, 9)[:3], (0, 0, 255))

            def bigger(dialog):  # editar: mantém o padrão da camada e muda a escala
                self.assertTrue(dialog.pattern.itemText(0).startswith("Padrão atual"))
                dialog.scale.setValue(200)
                return QDialog.DialogCode.Accepted

            with patch.object(FillLayerDialog, "exec", bigger):
                self.window.actions["fill.edit"].trigger()
            self.assertAlmostEqual(self.doc()["layers"][-1]["fill"]["scale"], 2.0)
            self.assertEqual(self.pixel(1, 0)[:3], (255, 0, 0))
            self.assertEqual(self.pixel(2, 0)[:3], (0, 0, 255))

            # degradê de três cores numa segunda camada; tudo vai para o .opx versão 5
            gradient = self.engine.fill_default(native.FILL_GRADIENT)
            gradient["stops"] = RGB3
            gradient["angle"] = 0.0
            self.assertTrue(self.engine.set_fill_layer(-1, gradient))
            self.assertEqual(len(self.doc()["layers"][-1]["fill"]["stops"]), 3)
            path = str(Path(folder) / "projeto.opx")
            self.assertTrue(self.engine.call("save", path, 0))
            self.assertEqual(Path(path).read_bytes()[4], 5)
            other = Engine()
            try:
                self.assertTrue(other.call("open", path))
                layers = other.state()["doc"]["layers"]
                self.assertEqual(layers[-2]["fill"]["pattern"], [2, 1])
                self.assertAlmostEqual(layers[-2]["fill"]["scale"], 2.0)
                self.assertEqual(len(layers[-1]["fill"]["stops"]), 3)
            finally:
                other.close()

    def test_fill_layer_dialog_keeps_two_color_gradients_compatible(self):
        spec = self.engine.fill_default(native.FILL_GRADIENT)
        dialog = FillLayerDialog(self.window, spec, light=True)
        result = dialog.spec()
        self.assertEqual(result["stops"], [])  # duas paradas nas pontas viram as duas cores
        dialog.gradient_editor.set_stops(RGB3)
        result = dialog.spec()
        self.assertEqual(len(result["stops"]), 3)
        self.assertEqual(result["color"], [1, 0, 0, 1])
        self.assertEqual(result["color2"], [0, 0, 1, 1])
        dialog.deleteLater()

    # ---- amostras .aco/.ase ----

    def test_swatch_files_save_and_load(self):
        files = self.window.swatch_files
        grid = self.window.studio.swatches.grid
        grid.set_custom(["#d93a40", "#102030"])
        groups_before = len(grid.groups())
        with tempfile.TemporaryDirectory() as folder:
            for suffix in (".aco", ".ase"):
                path = str(Path(folder) / ("minhas" + suffix))
                self.assertTrue(files.save(path))
                self.assertIn("amostras gravadas", self.engine.state()["status"])
                read = self.engine.read_swatches(path)
                self.assertEqual(read, [("#D93A40", (217, 58, 64)), ("#102030", (16, 32, 48))])
                group = files.load(path)
                self.assertEqual(group, "minhas" if suffix == ".aco" else "minhas 2")  # nome repetido ganha número
                self.assertIn("2 amostras lidas", self.engine.state()["status"])
            self.assertEqual(len(grid.groups()), groups_before + 2)
            self.assertEqual(grid.swatch_name("minhas", 0), "#D93A40")
            # clique numa amostra do grupo carregado escolhe a cor da frente
            picked = []
            grid.colorPicked.connect(lambda target, color: picked.append((target, color.name())))
            grid.resize(240, grid.sizeHint().height())
            items = [item for item in grid._layout()[0] if item[0] == "swatch" and item[1] == "minhas"]
            QTest.mouseClick(grid, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                             items[1][3].center().toPoint())
            self.assertEqual(picked, [(0, "#102030")])
            grid.remove_group("minhas 2")
            self.assertEqual(len(grid.groups()), groups_before + 1)
            # arquivo que não é de amostras: recusado sem grupo novo, com o motivo
            junk = Path(folder) / "lixo.aco"
            junk.write_bytes(b"\x00\x07\x00\x01abc")
            self.assertIsNone(files.load(str(junk)))
            self.assertIn(".aco", self.engine.state()["status"])
            self.assertEqual(len(grid.groups()), groups_before + 1)
        with self.assertRaises(ValueError):
            self.engine.write_swatches("x.txt", [])
        self.assertFalse(files.save(None))
        self.assertIsNone(files.load(None))
        self.assertTrue(self.window.actions["swatches.save"].isEnabled() or not grid.custom)

    def test_swatch_groups_restore_ignores_bad_entries(self):
        grid = self.window.studio.swatches.grid
        grid.set_loaded([{"name": "Ok", "colors": ["#ff0000", "nada"], "names": ["Vermelho"]}, "lixo", {"name": "x"}])
        self.assertEqual(grid.loaded_groups(), [{"name": "Ok", "colors": ["#ff0000"], "names": ["Vermelho"]}])


if __name__ == "__main__":
    unittest.main()
