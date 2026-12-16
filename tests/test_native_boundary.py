"""A fronteira Python/C diante de entradas inválidas: nada disso pode derrubar a interface.

Usa só o motor (sem janela): o que se testa aqui é o contrato de `ui/native.py`
e da ponte `qx_*` — estado sempre legível, entradas ruins ignoradas ou recusadas.
"""

import math
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from ui.native import CMD, DIALOG_MESSAGE, Engine  # noqa: E402

LAYER_OPACITY, LAYER_RENAME = 3, 5


class NativeBoundary(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.engine.call("new", 32, 24, 0)

    def tearDown(self):
        self.engine.close()

    def layer(self, index=0):
        return self.engine.state()["doc"]["layers"][index]

    def test_state_survives_invalid_utf8_names(self):
        # bytes que não são UTF-8 chegam ao motor por um projeto corrompido ou por um caminho estranho
        self.engine.call("layer", 0, LAYER_RENAME, 0, b"\xff\xfe camada \xc3")
        name = self.layer()["name"]
        self.assertIn("camada", name)
        self.assertEqual(name.count("\ufffd"), 3)
        self.engine.call("layer", 0, LAYER_RENAME, 0, 'Ação "ç" \\ \t 日本')
        self.assertEqual(self.layer()["name"], 'Ação "ç" \\ \t 日本')

    def test_non_finite_numbers_are_ignored(self):
        self.engine.call("layer", 0, LAYER_OPACITY, 0.4, None)
        for bad in (math.nan, math.inf, -math.inf):
            self.engine.call("layer", 0, LAYER_OPACITY, bad, None)
            self.engine.call("setting", "size", bad)
            self.engine.call("setting", "fill_opacity", bad)
            self.engine.call("viewport", bad, 300.0)
            self.engine.call("pointer", 0, bad, 10.0, 0, 0)
            self.engine.call("pointer", 2, bad, 10.0, 0, 0)
            self.engine.call("scroll", 10.0, 10.0, bad)
            state = self.engine.state()  # json.loads falharia com nan/inf no texto
            self.assertAlmostEqual(state["doc"]["layers"][0]["opacity"], 0.4, places=6)
            self.assertTrue(math.isfinite(state["settings"]["size"]))
            self.assertTrue(math.isfinite(state["doc"]["zoom"]))

    def test_unbound_names_are_refused(self):
        # qx_abi_version existe na DLL mas não tem assinatura em _SIGNATURES: sem argtypes,
        # o ctypes converteria pelos padrões; a chamada tem de falhar do lado Python
        for name in ("abi_version", "create", "nao_existe"):
            with self.assertRaisesRegex(AttributeError, f"qx_{name}"):
                self.engine.call(name)
        self.assertEqual(self.engine.state()["doc"]["w"], 32)  # o motor segue utilizável

    def test_colors_are_clamped(self):
        self.engine.call("color", 0, 999, -5, 128)
        self.assertEqual(self.engine.state()["fg"], [255, 0, 128])

    def test_overlong_and_empty_paths_are_refused(self):
        for path in ("", "C:/" + "a" * 2000 + ".png"):
            self.assertEqual(self.engine.call("open", path), 0)
            self.assertEqual(self.engine.call("dialog"), DIALOG_MESSAGE)
            self.assertEqual(self.engine.call("save", path, 0), 0)
            self.assertEqual(self.engine.call("dialog"), DIALOG_MESSAGE)
        state = self.engine.state()
        self.assertEqual(len(state["sessions"]), 1)
        self.assertEqual(state["sessions"][0]["path"], "")

    def test_failed_save_keeps_document_modified(self):
        self.engine.call("command", CMD["LAYER_NEW"])
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            missing = str(Path(directory) / "não existe" / "projeto.opx")
            self.assertEqual(self.engine.call("save", missing, 0), 0)
            session = self.engine.state()["sessions"][0]
            self.assertTrue(session["dirty"])
            self.assertEqual(session["path"], "")
            self.assertIn("projeto.opx", self.engine.state()["message"])

            target = Path(directory) / "edição.opx"
            self.assertEqual(self.engine.call("save", str(target), 0), 1)
            session = self.engine.state()["sessions"][0]
            self.assertFalse(session["dirty"])
            self.assertEqual(session["name"], "edição.opx")
            self.assertEqual(sorted(p.name for p in Path(directory).iterdir()), ["edição.opx"])  # sem .tmp

    def test_legacy_project_opens_without_a_path(self):
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            current = Path(directory) / "atual.opx"
            legacy = Path(directory) / "antigo.phx"
            self.assertEqual(self.engine.call("save", str(current), 0), 1)
            data = bytearray(current.read_bytes())
            self.assertEqual(bytes(data[:4]), b"OPX1")
            data[:4] = b"PHX1"  # assinatura gravada antes da mudança de nome
            legacy.write_bytes(data)
            self.assertEqual(self.engine.call("open", str(legacy)), 1)
            state = self.engine.state()
            session = state["sessions"][state["active"]]
            self.assertEqual(session["name"], "antigo.phx")
            self.assertEqual(session["path"], "")  # "Salvar" pede um .opx novo; o .phx fica intacto
            shutil.copy(current, Path(directory) / "copia.opx")
            self.assertEqual(self.engine.call("open", str(Path(directory) / "copia.opx")), 1)
            state = self.engine.state()
            self.assertTrue(state["sessions"][state["active"]]["path"].endswith("copia.opx"))

    def test_text_layer_buffer_must_match_dimensions(self):
        spec = {"kind": "text", "text": "OpenPix Studio"}
        with self.assertRaises(ValueError):
            self.engine.put_text_layer(-1, bytes(4 * 4 * 4 - 1), 4, 4, 0, 0, "Texto", spec)
        with self.assertRaises(ValueError):
            self.engine.put_text_layer(-1, b"", 0, 0, 0, 0, "Texto", spec)
        self.assertEqual(len(self.engine.state()["doc"]["layers"]), 1)
        self.assertTrue(self.engine.put_text_layer(-1, bytes(4 * 4 * 4), 4, 4, 1, 2, "Texto", spec))
        self.assertEqual(self.engine.layer_source(1), spec)

    def test_unreadable_layer_source_is_not_text(self):
        # dados de origem vêm do arquivo de projeto: podem não ser o JSON que a interface gravou
        for raw in (b"isto nao e json", b'["lista"]', b'{"text":"\xff"}'):
            self.assertEqual(
                self.engine.call("text_layer_put", -1, bytes(2 * 2 * 4), 2, 2, 0, 0, b"Camada", raw), 1
            )
            index = self.engine.state()["doc"]["active"]
            self.assertTrue(self.layer(index)["generated"])
            self.assertIsNone(self.engine.layer_source(index))


if __name__ == "__main__":
    unittest.main()
