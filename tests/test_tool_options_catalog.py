"""A barra de opções monta seus controles a partir do catálogo do motor.

Cada controle (número, caixa ou lista) corresponde a uma opção descrita em `qx_catalog`
("settings"): o tipo do controle combina com o tipo da opção e a faixa do campo é a
faixa da tabela, na escala em que o controle mostra o valor. Uma opção que o motor
declara e nenhuma ferramenta mostra é um erro: a barra precisa saber dela.
"""

import os
from pathlib import Path
import sys
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent  # noqa: E402
from PySide6.QtWidgets import QApplication, QCheckBox, QComboBox, QSpinBox  # noqa: E402
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.native import TOOL_BRUSH, TOOLS, Engine  # noqa: E402
from ui.window import Window  # noqa: E402

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")

WIDGET_KINDS = {QSpinBox: ("float", "int"), QCheckBox: ("bool",), QComboBox: ("int", "bool")}


class ToolOptionsCatalog(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.show()
        self.engine.call("new", 60, 40, 0)
        self.engine.call("define_pattern", "Padrão")  # o carimbo de padrão só lista com um padrão na biblioteca
        self.window.refresh()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    def catalog(self):
        return {item["name"]: item for item in self.engine.settings()}

    def test_every_control_matches_the_catalog(self):
        catalog = self.catalog()
        shown = set()
        # cada ferramenta nos dois modos de forma: “Nova camada” só aparece no modo Pixels
        for tool, vector in [(t, v) for t in range(len(TOOLS)) for v in (1.0, 0.0)]:
            self.engine.call("tool", tool)
            self.engine.call("setting", "shape_vector", vector)
            self.window.refresh()
            for key, (control, multiplier) in self.window.options.controls.items():
                where = (TOOLS[tool][0], key)
                self.assertIn(key, catalog, where)
                info = catalog[key]
                self.assertTrue(info["in_state"], where)
                self.assertIn(info["kind"], WIDGET_KINDS[type(control)], where)
                if isinstance(control, QSpinBox):
                    self.assertEqual((control.minimum(), control.maximum()),
                                     (round(info["min"] * multiplier), round(info["max"] * multiplier)), where)
                elif isinstance(control, QComboBox) and info["kind"] == "bool":
                    self.assertEqual(control.count(), 2, where)  # a lista de uma opção booleana tem dois estados
                shown.add(key)
        self.assertEqual(shown, {name for name, info in catalog.items() if info["in_state"]})

    def test_option_outside_the_catalog_fails_loudly(self):
        self.engine.call("tool", TOOL_BRUSH)
        self.window.refresh()
        self.window.options.info.pop("size")
        self.window.options.invalidate()
        with self.assertRaises(KeyError):
            self.window.refresh()
