"""Cópias para recuperação (especificacao/19) pela janela real.

Cópia só do que mudou, sem tocar no caminho nem no estado "alterado"; apagar a
cópia ao salvar e ao fechar; execuções que caíram (trava solta) oferecidas na
próxima abertura; outra janela viva não tem as cópias roubadas; intervalo nas
Preferências.
"""

import ctypes as C
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent
from PySide6.QtWidgets import QApplication
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.features.recovery import Recovery
from ui.native import CMD, Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")


class RecoveryUI(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.path = Path(self.folder.name)
        self.windows = []

    def tearDown(self):
        for window, engine in self.windows:
            window.recovery._release()
            window.hide()
            window.deleteLater()
            APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
            APP.processEvents()
            engine.close()
        self.folder.cleanup()

    def open_window(self):
        engine = Engine()
        window = Window(engine, restore=False)
        window.recovery.set_folder(self.path)
        self.windows.append((window, engine))
        return window, engine

    def paint(self, window, engine, rgb=(200, 10, 10)):
        engine.call("color", 0, *rgb)
        window.run(CMD["SELECT_ALL"])
        window.run(CMD["FILL_FG"])
        window.run(CMD["DESELECT"])
        window.refresh()

    def pixel(self, engine, x, y):
        d = engine.state()["doc"]
        data = C.string_at(engine.call("pixels"), d["w"] * d["h"] * 4)
        i = (y * d["w"] + x) * 4
        return tuple(data[i:i + 4])

    def copies(self):
        """Cópias de recuperação (o nome começa pela execução); projetos salvos ficam de fora."""
        runs = {window.recovery.run for window, _ in self.windows}
        return sorted(p.name for p in self.path.glob("*.opx") if p.name.split("-")[0] in runs)

    def test_copies_only_changes_and_cleans_on_save_and_close(self):
        window, engine = self.open_window()
        recovery = window.recovery
        self.assertIsNone(Recovery(window).folder)  # sem pasta: nada a gravar
        engine.call("new", 30, 20, 0)
        window.refresh()
        self.assertEqual(recovery.save_now(), 0)  # documento novo, sem alterações
        self.paint(window, engine)
        session = engine.state()["sessions"][0]
        self.assertTrue(session["dirty"])
        self.assertEqual(recovery.save_now(), 1)
        self.assertEqual(recovery.save_now(), 0)  # nada mudou desde a cópia
        self.assertEqual(len(self.copies()), 1)
        after = engine.state()["sessions"][0]
        self.assertTrue(after["dirty"])  # a cópia não conta como salvar
        self.assertEqual(after["path"], session["path"])
        index = json.loads((self.path / f"{recovery.run}.json").read_text(encoding="utf-8"))
        self.assertEqual(list(index["documents"].values())[0]["name"], session["name"])
        self.paint(window, engine, (10, 200, 10))
        self.assertEqual(recovery.save_now(), 1)  # mudou de novo
        # salvar o projeto apaga a cópia
        project = str(self.path / "projeto.opx")
        self.assertTrue(engine.call("save", project, 0))
        window.refresh()
        self.assertEqual(self.copies(), [])
        # fechar sem salvar também (a pergunta de salvar fica com a janela)
        self.paint(window, engine)
        self.assertEqual(recovery.save_now(), 1)
        engine.call("close", 0, 1)
        window.refresh()
        self.assertEqual(self.copies(), [])
        recovery._release()
        self.assertFalse((self.path / f"{recovery.run}.json").exists())

    def test_crashed_run_is_offered_and_recovered(self):
        window, engine = self.open_window()
        engine.call("new", 30, 20, 0)
        self.paint(window, engine, (12, 34, 56))
        project = str(self.path / "trabalho.opx")
        self.assertTrue(engine.call("save", project, 0))
        self.paint(window, engine, (90, 80, 70))
        engine.call("new", 10, 10, 0)  # segundo documento, sem arquivo
        self.paint(window, engine, (1, 2, 3))
        self.assertEqual(window.recovery.save_now(), 2)
        # a janela continua aberta: outra execução não vê as cópias como órfãs
        other, other_engine = self.open_window()
        self.assertEqual(other.recovery.orphans(), [])
        # "queda": a trava some sem o fim normal
        window.recovery.lock.unlock()
        orphans = other.recovery.orphans()
        self.assertEqual(len(orphans), 2)
        self.assertEqual(other.recovery.recover(orphans), 2)
        sessions = other_engine.state()["sessions"]
        self.assertEqual(len(sessions), 2)
        self.assertTrue(all(session["dirty"] for session in sessions))
        self.assertEqual(sessions[0]["path"], project)  # salvar volta ao arquivo original
        self.assertEqual(sessions[1]["path"], "")
        other_engine.call("activate", 0)
        other.refresh()
        self.assertEqual(self.pixel(other_engine, 5, 5)[:3], (90, 80, 70))
        self.assertIn("Recuperar", other_engine.state()["doc"]["history"][0])
        self.assertEqual([p.name for p in self.path.glob(f"{window.recovery.run}*")], [])  # cópias antigas apagadas

    def test_discard_and_interval_preference(self):
        window, engine = self.open_window()
        engine.call("new", 8, 8, 0)
        self.paint(window, engine)
        window.recovery.save_now()
        window.recovery.lock.unlock()
        other, _ = self.open_window()
        orphans = other.recovery.orphans()
        self.assertEqual(len(orphans), 1)
        other.recovery.discard(orphans)
        self.assertEqual(other.recovery.orphans(), [])
        self.assertEqual(self.copies(), [])
        # índice estranho ou que aponta para fora da pasta: ignorado
        (self.path / "estranho.json").write_text(json.dumps({"documents": {"../fora.opx": {}}}), encoding="utf-8")
        (self.path / "quebrado.json").write_text("{", encoding="utf-8")
        self.assertEqual(other.recovery.orphans(), [])
        # intervalo pelas Preferências
        preferences = other.preferences
        self.assertEqual(preferences.values()["autosave_minutes"], 2)
        preferences.apply("autosave_minutes", 0)
        self.assertFalse(other.recovery.timer.isActive())
        preferences.apply("autosave_minutes", 5)
        self.assertTrue(other.recovery.timer.isActive())
        self.assertEqual(other.recovery.timer.interval(), 5 * 60_000)
        preferences.apply("autosave_minutes", 500)
        self.assertEqual(other.recovery.minutes, 60)

    def test_damaged_copy_is_reported_without_a_document(self):
        window, engine = self.open_window()
        bad = self.path / "quebrado.opx"
        bad.write_bytes(b"OPX\x00\x05nada")
        self.assertFalse(engine.call("open_recovery", str(bad), "", "Quebrado"))
        window.refresh()
        self.assertEqual(engine.state()["sessions"], [])
        self.assertIn("Quebrado", engine.state()["status"])


if __name__ == "__main__":
    unittest.main()
