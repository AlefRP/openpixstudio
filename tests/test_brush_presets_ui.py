"""Predefinições de pincel (especificacao/19) pela barra de opções real."""

import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent
from PySide6.QtWidgets import QApplication, QMenu
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.features.brush_presets import BUILT_IN, FILE_NAME, BrushPresets
from ui.native import TOOL_DODGE, Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")


class BrushPresetsUI(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.show()
        self.engine.call("new", 40, 30, 0)
        self.window.refresh()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    def settings(self):
        return self.engine.state()["settings"]

    def menu_texts(self, tool=7):
        menu = QMenu()
        self.window.options.preset_menu(menu, tool)
        texts = []
        for action in menu.actions():
            texts.append(action.text())
            if action.menu():
                texts.extend("  " + sub.text() for sub in action.menu().actions())
        menu.deleteLater()
        return texts

    def test_button_only_for_brush_tools_and_builtin_apply(self):
        self.window.choose_tool(7)
        self.assertIsNotNone(self.window.options.preset_button)
        self.window.choose_tool(1)  # letreiro: sem pincel
        self.assertIsNone(self.window.options.preset_button)
        self.window.choose_tool(7)
        texts = self.menu_texts()
        self.assertEqual(texts[:len(BUILT_IN)], [name for name, _ in BUILT_IN])
        self.assertIn("Salvar o pincel atual…", texts)
        presets = self.window.brush_presets
        self.assertTrue(presets.apply(2))  # aerógrafo
        settings = self.settings()
        self.assertEqual(settings["size"], 80)
        self.assertAlmostEqual(settings["flow"], 0.1, places=5)
        self.assertAlmostEqual(settings["hardness"], 0.0)
        self.assertEqual(self.window.options.controls["size"][0].value(), 80)  # a barra acompanha
        self.assertFalse(presets.apply(99))
        # a mesma predefinição vale para outro pincel (Subexposição) sem mexer no do Pincel
        self.window.choose_tool(TOOL_DODGE)
        self.assertTrue(presets.apply(0))
        self.assertEqual(self.settings()["size"], 10)
        self.window.choose_tool(7)
        self.assertEqual(self.settings()["size"], 80)

    def test_user_presets_save_remove_and_disk(self):
        self.window.choose_tool(7)
        self.window.set_setting("size", 33)
        self.window.set_setting("hardness", 0.25)
        self.window.set_setting("tip", 0)
        with tempfile.TemporaryDirectory() as folder:
            presets = self.window.brush_presets
            presets.folder = Path(folder)
            self.assertTrue(presets.save_current("  Meu   pincel "))
            self.assertFalse(presets.save_current("   "))
            self.assertEqual([name for name, _ in presets.user], ["Meu pincel"])
            self.assertTrue(presets.save_current("Meu pincel"))  # mesmo nome substitui
            self.assertEqual(len(presets.user), 1)
            self.assertIn("  Meu pincel", self.menu_texts())  # submenu Remover
            data = json.loads((Path(folder) / FILE_NAME).read_text(encoding="utf-8"))
            self.assertEqual(data["presets"][0]["values"]["size"], 33)
            # outra janela lê o arquivo; entradas estranhas ficam de fora
            data["presets"].append({"name": "Ruim", "values": {"size": "grande", "flow": 0.5, "desconhecida": 1}})
            data["presets"].append({"values": {}})
            (Path(folder) / FILE_NAME).write_text(json.dumps(data), encoding="utf-8")
            other = BrushPresets(self.window, folder)
            self.assertEqual([name for name, _ in other.user], ["Meu pincel", "Ruim"])
            self.assertEqual(other.user[1][1], {"flow": 0.5})
            self.window.set_setting("size", 5)
            self.assertTrue(other.apply(len(BUILT_IN)))
            self.assertEqual(self.settings()["size"], 33)
            self.assertAlmostEqual(self.settings()["hardness"], 0.25)
            other.remove(0)
            self.assertEqual([name for name, _ in other.user], ["Ruim"])
            (Path(folder) / FILE_NAME).write_text("{", encoding="utf-8")
            broken = BrushPresets(self.window, folder)
            self.assertEqual(broken.user, [])
            presets.folder = None

    def test_missing_sampled_tip_falls_back_to_round(self):
        self.window.choose_tool(7)
        presets = self.window.brush_presets
        presets.user = [("Ponta sumida", {"size": 12, "tip": 7})]
        self.assertTrue(presets.apply(len(BUILT_IN)))
        self.assertEqual(self.settings()["tip"], 0)
        self.assertEqual(self.settings()["size"], 12)


if __name__ == "__main__":
    unittest.main()
