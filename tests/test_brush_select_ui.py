"""Leva 3b pela interface real e pela fronteira Python/C (especificacao/19).

Caixa de ferramentas e barra de opções das ferramentas novas, marcador de origem
do Pincel do histórico, bibliotecas de pontas e padrões (com gravação em disco),
seleção rápida, laço magnético, olhos vermelhos e borracha mágica.
"""

import ctypes as C
import os
from pathlib import Path
import sys
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent, QPoint, Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QComboBox
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.components.toolbox import TOOL_LAYOUT
from ui.native import (
    CMD,
    TOOL_BG_ERASER,
    TOOL_COLOR_REPLACE,
    TOOL_HISTORY_BRUSH,
    TOOL_MAGIC_ERASER,
    TOOL_MAGNETIC_LASSO,
    TOOL_PATTERN_STAMP,
    TOOL_QUICK_SELECT,
    TOOL_RED_EYE,
    TOOLS,
    Engine,
)
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")

NEW_TOOLS = (TOOL_HISTORY_BRUSH, TOOL_BG_ERASER, TOOL_MAGIC_ERASER, TOOL_COLOR_REPLACE, TOOL_RED_EYE,
             TOOL_MAGNETIC_LASSO, TOOL_QUICK_SELECT, TOOL_PATTERN_STAMP)


class BrushSelectUI(unittest.TestCase):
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

    def drag(self, points, modifier=Qt.KeyboardModifier.NoModifier):
        canvas = self.window.canvas
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, modifier, self.screen(*points[0]))
        for x, y in points[1:]:
            QTest.mouseMove(canvas, self.screen(x, y))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, modifier, self.screen(*points[-1]))
        self.window.refresh()

    def click(self, x, y):
        QTest.mouseClick(self.window.canvas, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         self.screen(x, y))
        self.window.refresh()

    def fill_rect(self, rect, rgb):
        """Seleciona `rect` com o letreiro e preenche com a cor; deixa sem seleção."""
        self.engine.call("color", 0, *rgb)
        self.window.choose_tool(1)
        x0, y0, x1, y1 = rect
        self.drag([(x0, y0), (x1, y1)])
        self.window.run(CMD["FILL_FG"])
        self.window.run(CMD["DESELECT"])
        self.window.refresh()

    # ---- caixa de ferramentas e barra de opções ----

    def test_toolbox_groups_and_shortcuts(self):
        grouped = {tool for entry in TOOL_LAYOUT if isinstance(entry, tuple) for tool in entry}
        self.assertTrue(set(NEW_TOOLS) <= grouped)
        self.assertEqual(grouped, set(range(len(TOOLS))))  # toda ferramenta do motor tem lugar na caixa
        for tool in NEW_TOOLS:
            self.window.choose_tool(tool)
            self.assertEqual(self.engine.state()["tool"], tool)
            chip = self.window.options.findChild(QComboBox)  # a barra se monta sem erro
            del chip
        QTest.keyClick(self.window.canvas, Qt.Key.Key_Y)
        self.window.refresh()
        self.assertEqual(self.engine.state()["tool"], TOOL_HISTORY_BRUSH)

    def test_options_for_new_tools(self):
        options = self.window.options
        expected = {
            TOOL_BG_ERASER: {"tolerance", "contiguous", "sample_once", "protect_fg"},
            TOOL_COLOR_REPLACE: {"tolerance", "contiguous", "sample_once"},
            TOOL_MAGIC_ERASER: {"tolerance", "contiguous", "all_layers", "fill_opacity"},
            TOOL_RED_EYE: {"pupil", "darken"},
            TOOL_MAGNETIC_LASSO: {"selection", "lasso_width", "lasso_contrast", "lasso_frequency"},
            TOOL_QUICK_SELECT: {"selection", "size", "all_layers"},
            7: {"symmetry", "tip"},
            TOOL_HISTORY_BRUSH: {"size", "opacity", "tip"},
        }
        for tool, keys in expected.items():
            self.window.choose_tool(tool)
            self.assertTrue(keys <= set(options.controls), (TOOLS[tool][0], set(options.controls)))
        self.window.choose_tool(TOOL_MAGIC_ERASER)
        self.assertEqual(len([k for k in options.controls if k == "tolerance"]), 1)
        # carimbo de padrão sem padrão: só a dica de como definir
        self.window.choose_tool(TOOL_PATTERN_STAMP)
        self.assertNotIn("pattern", options.controls)
        self.assertIn("aligned", options.controls)

    def test_match_settings_are_per_tool(self):
        self.window.choose_tool(4)  # varinha
        self.window.set_setting("tolerance", 10)
        self.window.choose_tool(TOOL_BG_ERASER)
        self.assertEqual(self.engine.state()["settings"]["tolerance"], 50)  # padrão próprio
        self.window.set_setting("tolerance", 77)
        self.window.set_setting("contiguous", 0)
        self.window.choose_tool(TOOL_COLOR_REPLACE)
        self.assertEqual(self.engine.state()["settings"]["tolerance"], 60)
        self.window.choose_tool(4)
        settings = self.engine.state()["settings"]
        self.assertEqual((settings["tolerance"], settings["contiguous"]), (10, 1))
        self.window.choose_tool(TOOL_BG_ERASER)
        settings = self.engine.state()["settings"]
        self.assertEqual((settings["tolerance"], settings["contiguous"]), (77, 0))
        # valores fora da faixa são limitados no motor
        self.window.choose_tool(7)
        self.window.set_setting("symmetry", 9)
        self.assertEqual(self.engine.state()["settings"]["symmetry"], 3)
        self.window.set_setting("tip", 5)  # biblioteca vazia
        self.assertEqual(self.engine.state()["settings"]["tip"], 0)

    def test_symmetry_combo_paints_mirrored(self):
        self.window.choose_tool(7)
        combo = self.window.options.controls["symmetry"][0]
        combo.setCurrentIndex(1)
        self.assertEqual(self.engine.state()["settings"]["symmetry"], 1)
        self.window.set_setting("size", 4)
        self.window.set_setting("hardness", 1)
        self.engine.call("color", 0, 0, 0, 0)
        self.drag([(10, 10), (12, 10)])
        self.assertEqual(self.pixel(11, 10)[0], 0)
        self.assertEqual(self.pixel(48, 10)[0], 0)  # espelho em volta de x = 30
        self.assertEqual(len(self.doc()["history"]), 2)

    # ---- pincel do histórico ----

    def test_history_source_marker_and_brush(self):
        self.fill_rect((0, 0, 59, 39), (200, 30, 30))
        history = self.doc()["history"]
        self.assertEqual(self.doc()["history_source"], 0)
        studio_list = self.window.studio.history
        first = studio_list.item(0)
        self.assertEqual(first.toolTip(), "Origem do Pincel do histórico")
        # clicar na coluna do ícone escolhe a origem sem voltar ao estado
        row = len(history) - 1
        rect = studio_list.visualItemRect(studio_list.item(row))
        QTest.mouseClick(studio_list.viewport(), Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         QPoint(6, rect.center().y()))
        self.window.refresh()
        self.assertEqual(self.doc()["history_source"], row)
        self.assertEqual(self.doc()["history_index"], row)
        self.assertEqual(studio_list.item(row).toolTip(), "Origem do Pincel do histórico")
        # volta a origem para o estado inicial (branco) e pinta com o pincel do histórico
        rect = studio_list.visualItemRect(studio_list.item(0))
        QTest.mouseClick(studio_list.viewport(), Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         QPoint(6, rect.center().y()))
        self.window.refresh()
        self.assertEqual(self.doc()["history_source"], 0)
        self.window.choose_tool(TOOL_HISTORY_BRUSH)
        self.window.set_setting("size", 8)
        self.window.set_setting("hardness", 1)
        self.drag([(20, 20), (30, 20)])
        self.assertEqual(self.pixel(25, 20)[:3], (255, 255, 255))
        self.assertEqual(self.pixel(50, 5)[:3], (200, 30, 30))
        self.assertEqual(self.doc()["history"][-1], TOOLS[TOOL_HISTORY_BRUSH][0])

    # ---- bibliotecas ----

    def test_define_tip_and_pattern_round_trip(self):
        self.fill_rect((10, 10, 13, 25), (0, 0, 0))  # barra preta
        self.window.choose_tool(1)
        self.drag([(5, 5), (30, 30)])
        libraries = self.window.libraries
        self.assertIsNone(libraries.folder)  # janela de teste: nada em disco
        self.window.choose_tool(7)
        self.assertEqual(libraries.define_tip(), 1)
        state = self.engine.state()
        self.assertEqual(state["library"]["tips"], 1)
        self.assertEqual(state["settings"]["tip"], 1)
        tip = self.window.options.controls["tip"][0]
        self.assertEqual(tip.count(), 2)
        self.assertFalse(tip.itemIcon(1).isNull())  # prévia da ponta
        self.assertEqual(libraries.define_pattern(name="Listras"), 0)
        self.assertEqual(self.engine.state()["library"]["patterns"], ["Listras"])
        self.window.choose_tool(TOOL_PATTERN_STAMP)
        self.assertIn("pattern", self.window.options.controls)
        self.assertFalse(self.window.options.controls["pattern"][0].itemIcon(0).isNull())

        with tempfile.TemporaryDirectory() as folder:
            libraries.folder = Path(folder)
            libraries.save()
            self.assertTrue((Path(folder) / "pontas" / "ponta-001.png").is_file())
            self.assertTrue((Path(folder) / "padroes" / "padrao-001.png").is_file())
            other = Engine()
            try:
                window = Window(other, restore=False)
                window.libraries.folder = Path(folder)
                window.libraries.load()
                state = other.state()
                self.assertEqual(state["library"]["tips"], 1)
                self.assertEqual(state["library"]["patterns"], ["Listras"])
                window.deleteLater()
            finally:
                APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
                other.close()
            libraries.folder = None
        # remover a ponta em uso: o pincel volta à redonda
        self.window.choose_tool(7)
        libraries.remove_tip()
        self.assertEqual(self.engine.state()["library"]["tips"], 0)
        self.assertEqual(self.engine.state()["settings"]["tip"], 0)

    def test_library_files_from_outside_are_checked(self):
        with tempfile.TemporaryDirectory() as folder:
            patterns = Path(folder) / "padroes"
            patterns.mkdir()
            (patterns / "padroes.json").write_text('[{"file": "../fora.png", "name": "x"}, 5, {"file": 3}]',
                                                   encoding="utf-8")
            (Path(folder) / "pontas").mkdir()
            (Path(folder) / "pontas" / "ponta-001.png").write_bytes(b"nao e png")
            self.window.libraries.folder = Path(folder)
            self.window.libraries.load()
            self.window.libraries.folder = None
            state = self.engine.state()
            self.assertEqual(state["library"]["tips"], 0)
            self.assertEqual(state["library"]["patterns"], [])

    # ---- seleções e ferramentas de clique ----

    def test_quick_select_by_painting(self):
        self.fill_rect((0, 0, 29, 39), (0, 0, 0))  # metade esquerda preta
        self.window.choose_tool(TOOL_QUICK_SELECT)
        self.window.set_setting("size", 6)
        history = len(self.doc()["history"])
        self.drag([(8, 10), (10, 15), (12, 20)])
        self.assertEqual(len(self.doc()["history"]), history + 1)
        self.assertEqual(self.doc()["history"][-1], TOOLS[TOOL_QUICK_SELECT][0])
        bounds = self.doc()["selection_bounds"]
        # só a metade preta (o letreiro de fill_rect cobre 29 ou 30 colunas, conforme o zoom da janela)
        black = next(x for x in range(60) if self.pixel(x, 20)[0] != 0)
        self.assertEqual((bounds[0], bounds[2]), (0, black))
        count = C.c_int()
        self.engine.call("outline", C.byref(count))
        self.assertGreater(count.value, 0)

    def test_magnetic_lasso_follows_edges(self):
        self.fill_rect((15, 10, 44, 29), (0, 0, 0))  # retângulo preto
        self.window.choose_tool(TOOL_MAGNETIC_LASSO)
        self.window.set_setting("lasso_frequency", 100)
        history = len(self.doc()["history"])
        canvas = self.window.canvas
        for x, y in ((15, 10), (44, 10), (44, 29), (15, 29)):
            QTest.mouseMove(canvas, self.screen(x, y))
            self.click(x, y)
        QTest.keyClick(canvas, Qt.Key.Key_Return)
        self.window.refresh()
        self.assertEqual(len(self.doc()["history"]), history + 1)
        bounds = self.doc()["selection_bounds"]
        self.assertLessEqual(abs(bounds[0] - 15), 2)
        self.assertLessEqual(abs(bounds[0] + bounds[2] - 45), 2)

    def test_red_eye_and_magic_eraser_clicks(self):
        self.fill_rect((25, 15, 32, 22), (230, 20, 30))
        self.window.choose_tool(TOOL_RED_EYE)
        history = len(self.doc()["history"])
        self.click(28, 18)
        self.assertEqual(len(self.doc()["history"]), history + 1)
        r, g, _, _ = self.pixel(28, 18)
        self.assertLessEqual(r, g + 10)
        self.window.choose_tool(TOOL_MAGIC_ERASER)
        self.click(2, 2)
        self.assertEqual(self.pixel(2, 2)[3], 0)
        self.assertEqual(self.doc()["history"][-1], TOOLS[TOOL_MAGIC_ERASER][0])
        self.window.run(CMD["UNDO"])
        self.assertEqual(self.pixel(2, 2)[3], 255)


if __name__ == "__main__":
    unittest.main()
