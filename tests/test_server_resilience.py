"""Servidores de automação diante de um defeito do programa (plano P1-3).

Um TypeError/KeyError/AttributeError dentro de um comando não é culpa do pedido:
o servidor `serve` responde erro, o `mcp` responde `isError` (tools/call) ou erro
JSON-RPC -32603 (demais métodos), o detalhe vai para o registro de falhas e o
servidor continua atendendo os pedidos seguintes na mesma conexão.
"""

import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from PySide6.QtWidgets import QApplication  # noqa: E402
from ui.automation import protocol  # noqa: E402
from ui.automation.session import AutomationSession  # noqa: E402

APP = QApplication.instance() or QApplication([])


def lines(*messages):
    return io.BytesIO(b"".join(json.dumps(m).encode("utf-8") + b"\n" for m in messages))


def replies(sink):
    return [json.loads(line) for line in sink.getvalue().decode("utf-8").splitlines()]


class Resilience(unittest.TestCase):
    def setUp(self):
        self.session = AutomationSession()
        self.session.run("doc.new", {"width": 8, "height": 8})
        self.logs = tempfile.TemporaryDirectory(prefix="openpixstudio-log-")
        self.env = mock.patch.dict(os.environ, {"OPENPIXSTUDIO_LOG_DIR": self.logs.name})
        self.env.start()
        self.stderr = mock.patch.object(sys, "stderr", io.StringIO())  # o eco do registro
        self.stderr.start()

    def tearDown(self):
        self.stderr.stop()
        self.env.stop()
        self.logs.cleanup()
        self.session.close()

    def logged(self):
        return "".join(p.read_text(encoding="utf-8") for p in Path(self.logs.name).glob("*.log"))

    def test_serve_answers_and_keeps_going(self):
        sink = io.BytesIO()
        source = lines({"id": 1, "method": "run", "params": {"id": "layer.new"}},
                       {"id": 2, "method": "inspect"})
        real_run = self.session.run
        calls = []

        def broken_once(*args, **kwargs):
            calls.append(args)
            if len(calls) == 1:
                raise TypeError("defeito de teste")
            return real_run(*args, **kwargs)

        with mock.patch.object(self.session, "run", side_effect=broken_once):
            protocol.serve(self.session, source, sink)
        first, second = replies(sink)
        self.assertFalse(first["ok"])
        self.assertEqual(first["id"], 1)
        self.assertIn("erro interno do OpenPix Studio (TypeError: defeito de teste)", first["error"])
        self.assertTrue(second["ok"])  # mesma conexão, pedido seguinte atendido
        self.assertIn("TypeError: defeito de teste", self.logged())

    def test_mcp_tool_defect_is_an_error_result(self):
        sink = io.BytesIO()
        source = lines(
            {"jsonrpc": "2.0", "id": 1, "method": "tools/call",
             "params": {"name": "inspect_document", "arguments": {}}},
            {"jsonrpc": "2.0", "id": 2, "method": "ping"})
        with mock.patch.object(self.session, "inspect", side_effect=KeyError("campo")):
            protocol.mcp(self.session, source, sink)
        first, second = replies(sink)
        self.assertTrue(first["result"]["isError"])
        self.assertIn("KeyError", first["result"]["content"][0]["text"])
        self.assertEqual(second, {"jsonrpc": "2.0", "id": 2, "result": {}})
        self.assertIn("KeyError: 'campo'", self.logged())

    def test_mcp_defect_outside_tools_is_internal_error(self):
        sink = io.BytesIO()
        source = lines({"jsonrpc": "2.0", "id": 1, "method": "tools/list"},
                       {"jsonrpc": "2.0", "id": 2, "method": "ping"})
        with mock.patch.object(protocol, "TOOLS", new=None):  # list(None) → TypeError
            protocol.mcp(self.session, source, sink)
        first, second = replies(sink)
        self.assertEqual(first["error"]["code"], protocol.INTERNAL_ERROR)
        self.assertIn("TypeError", first["error"]["message"])
        self.assertEqual(second["result"], {})

    def test_unknown_tool_is_still_invalid_params(self):
        # o tratamento amplo não engole os erros de protocolo
        sink = io.BytesIO()
        source = lines({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                        "params": {"name": "nao_existe", "arguments": {}}})
        protocol.mcp(self.session, source, sink)
        self.assertEqual(replies(sink)[0]["error"]["code"], protocol.INVALID_PARAMS)
        self.assertEqual(self.logged(), "")


if __name__ == "__main__":
    unittest.main()
