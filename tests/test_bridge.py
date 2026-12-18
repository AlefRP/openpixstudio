"""Ponte da linha de comando para a janela aberta (especificacao/20, `--bridge`).

Uma janela real (Qt offscreen) liga o controle; a CLI roda num processo à parte,
enquanto o teste processa os eventos da janela. Confere: o documento visto muda,
um estado por comando, a vista do usuário fica, senha errada é recusada, pastas
liberadas valem também na janela, diálogo aberto bloqueia e controle desligado
não deixa arquivo nem porta.
"""

import ctypes as C
import io
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
CONTROL_DIR = tempfile.TemporaryDirectory(prefix="openpixstudio-control-")
os.environ["OPENPIXSTUDIO_CONTROL_FILE"] = str(Path(CONTROL_DIR.name) / "control.json")

from PySide6.QtCore import QEvent
from PySide6.QtWidgets import QApplication
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.native import Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")
ENV = {**os.environ, "PYTHONPATH": str(ROOT), "QT_QPA_PLATFORM": "offscreen"}


def pump_until(done, timeout=90.0):
    end = time.monotonic() + timeout
    while not done():
        if time.monotonic() > end:
            raise TimeoutError("a CLI não terminou a tempo")
        APP.processEvents()
        time.sleep(0.002)


def cli(*argv, stdin=None):
    """Roda openpixstudio-cli num processo e atende a janela enquanto ele trabalha."""
    process = subprocess.Popen([sys.executable, "-B", "-m", "ui.cli", *map(str, argv)], env=ENV,
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               cwd=tempfile.gettempdir())
    output = {}

    def talk():
        output["out"], output["err"] = process.communicate(stdin, timeout=120)

    worker = threading.Thread(target=talk)
    worker.start()
    pump_until(lambda: not worker.is_alive())
    worker.join()
    return process.returncode, output["out"].decode("utf-8"), output["err"].decode("utf-8", "replace")


class Bridge(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.show()
        self.engine.call("new", 40, 30, 1)
        self.window.refresh()
        APP.processEvents()
        self.assertTrue(self.window.control.set_enabled(True))
        self.control = Path(os.environ["OPENPIXSTUDIO_CONTROL_FILE"])

    def tearDown(self):
        self.window.control.stop()
        self.window.hide()
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    def doc(self):
        return self.engine.state()["doc"]

    def pixel(self, x, y):
        d = self.doc()
        data = C.string_at(self.engine.call("pixels"), d["w"] * d["h"] * 4)
        i = (y * d["w"] + x) * 4
        return tuple(data[i:i + 4])

    def test_control_file_is_private_and_local(self):
        data = json.loads(self.control.read_text(encoding="utf-8"))
        self.assertEqual(data["port"], self.window.control.port)
        self.assertEqual(data["pid"], os.getpid())
        self.assertGreaterEqual(len(data["token"]), 32)
        self.assertEqual(self.window.control.server.serverAddress().toString(), "127.0.0.1")
        if os.name != "nt":
            self.assertEqual(self.control.stat().st_mode & 0o077, 0)

    def test_run_edits_the_open_document(self):
        self.engine.call("view", 2.0, 10.0, 8.0)  # o usuário está com zoom de 200%
        self.window.refresh()
        before = self.doc()
        history = len(before["history"])
        code, out, err = cli("run", "--bridge", "--cmd", "layer.new", "name=IA",
                             "--cmd", "select.rect", "x=2", "y=2", "width=6", "height=5",
                             "--cmd", "edit.fill", "color=#ff0000")
        self.assertEqual(code, 0, err)
        report = json.loads(out)
        self.assertTrue(report["ok"])
        doc = self.window.data["doc"]  # a janela já se atualizou
        self.assertEqual(doc["layers"][doc["active"]]["name"], "IA")
        self.assertEqual(self.pixel(3, 3), (255, 0, 0, 255))
        self.assertEqual(self.pixel(12, 12)[3], 0)
        # estados na própria janela: nova camada, nome, seleção e preenchimento
        self.assertEqual(len(doc["history"]), history + 4, doc["history"])
        self.assertAlmostEqual(doc["zoom"], 2.0)  # o gesto da seleção devolveu a vista
        self.assertAlmostEqual(doc["x"], before["x"], places=3)
        self.assertAlmostEqual(doc["y"], before["y"], places=3)
        self.assertEqual(len(self.window.data["sessions"]), 1)  # nada de motor próprio

    def test_mcp_over_bridge(self):
        messages = [
            {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}},
            {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {
                "name": "run_command", "arguments": {"id": "layer.new", "params": {"name": "Gerada"}}}},
            {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {
                "name": "preview_document", "arguments": {"max_side": 32}}},
            {"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {
                "name": "run_command", "arguments": {"id": "doc.close", "params": {"force": True}}}},
        ]
        payload = "".join(json.dumps(m) + "\n" for m in messages).encode("utf-8")
        code, out, err = cli("mcp", "--bridge", stdin=payload)
        self.assertEqual(code, 0, err)
        replies = {r["id"]: r for r in map(json.loads, out.splitlines())}
        self.assertFalse(replies[2]["result"]["isError"], replies[2])
        self.assertEqual(replies[3]["result"]["content"][0]["type"], "image")
        # fechar um documento com alterações não salvas fica com o usuário
        self.assertTrue(replies[4]["result"]["isError"])
        self.assertIn("usuário", replies[4]["result"]["content"][0]["text"])
        self.assertEqual(self.window.data["doc"]["layers"][-1]["name"], "Gerada")

    def test_roots_apply_inside_the_window(self):
        with tempfile.TemporaryDirectory() as allowed, tempfile.TemporaryDirectory() as other:
            requests = [
                {"id": 1, "method": "run", "params": {"id": "doc.export",
                                                       "params": {"path": str(Path(other) / "x.png")}}},
                {"id": 2, "method": "run", "params": {"id": "doc.export",
                                                       "params": {"path": str(Path(allowed) / "x.png")}}},
                {"id": 3, "method": "info"},
            ]
            payload = "".join(json.dumps(r) + "\n" for r in requests).encode("utf-8")
            code, out, err = cli("serve", "--bridge", "--write-root", allowed, stdin=payload)
            self.assertEqual(code, 0, err)
            replies = [json.loads(line) for line in out.splitlines()]
            self.assertFalse(replies[0]["ok"])
            self.assertIn("fora das pastas", replies[0]["error"])
            self.assertTrue(replies[1]["ok"], replies[1])
            self.assertTrue((Path(allowed) / "x.png").exists())
            self.assertTrue(replies[2]["result"]["live"] and replies[2]["result"]["restricted"])

    def test_wrong_token_is_refused(self):
        port, reply = self.window.control.port, {}

        def attempt():
            with socket.create_connection(("127.0.0.1", port), timeout=10) as sock:
                sock.sendall(b'{"id":1,"method":"hello","params":{"token":"errada"}}\n')
                stream = sock.makefile("rb")
                reply["first"] = json.loads(stream.readline())
                reply["after"] = stream.readline()  # conexão encerrada pela janela

        worker = threading.Thread(target=attempt)
        worker.start()
        pump_until(lambda: not worker.is_alive(), 20)
        self.assertFalse(reply["first"]["ok"])
        self.assertIn("senha", reply["first"]["error"])
        self.assertEqual(reply["after"], b"")
        self.assertEqual(len(self.doc()["layers"]), 1)

    def test_busy_window_refuses_changes(self):
        with patch("ui.features.control.QApplication.activeModalWidget", return_value=object()):
            code, out, err = cli("run", "--bridge", "--cmd", "layer.new")
        self.assertEqual(code, 1)
        self.assertIn("diálogo aberto", out + err)
        self.assertEqual(len(self.doc()["layers"]), 1)

    def test_internal_defect_keeps_control_alive(self):
        # defeito do programa dentro da janela (não um pedido ruim): a CLI recebe o erro
        # com o registro, e a conexão seguinte funciona
        with tempfile.TemporaryDirectory(prefix="openpixstudio-log-") as logs, \
                patch.dict(os.environ, {"OPENPIXSTUDIO_LOG_DIR": logs}), \
                patch.object(sys, "stderr", io.StringIO()), \
                patch("ui.features.control.respond", side_effect=TypeError("defeito de teste")):
            code, out, err = cli("run", "--bridge", "--cmd", "layer.new")
            self.assertTrue(list(Path(logs).glob("*.log")))
        self.assertEqual(code, 1)
        self.assertIn("erro interno do OpenPix Studio (TypeError: defeito de teste)", out + err)
        self.assertTrue(self.control.exists())
        code, out, err = cli("run", "--bridge", "--cmd", "layer.new")
        self.assertEqual(code, 0, err)
        self.assertEqual(len(self.doc()["layers"]), 2)

    def test_disabled_control_leaves_nothing(self):
        self.window.control.set_enabled(False)
        self.assertFalse(self.control.exists())
        code, _, err = cli("run", "--bridge", "--cmd", "layer.new")
        self.assertEqual(code, 1)
        self.assertIn("nenhuma janela", err)


if __name__ == "__main__":
    unittest.main()
