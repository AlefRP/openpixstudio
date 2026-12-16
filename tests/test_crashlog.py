"""Falhas não somem: registro de exceções e motor que não carrega (plano P1-2).

- exceção num slot do Qt (o PySide6 entrega ao sys.excepthook e segue) e numa thread
  vira texto no registro do dia, com versão e traceback; o aviso à interface sai uma
  vez por intervalo, não uma por exceção;
- sem stderr (executável sem console) o gancho não levanta;
- biblioteca ausente ou de outra ABI vira EngineLoadError com mensagem para pessoas,
  e `ui.main.main` mostra o diálogo e sai com 1 em vez de um traceback cru.
"""

import os
from pathlib import Path
import sys
import tempfile
import threading
import unittest
from unittest import mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from PySide6.QtCore import QTimer  # noqa: E402
from PySide6.QtWidgets import QApplication  # noqa: E402
from ui import crashlog, main as app_main, native  # noqa: E402

APP = QApplication.instance() or QApplication([])


class Hooks(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="openpixstudio-log-")
        self.env = mock.patch.dict(os.environ, {"OPENPIXSTUDIO_LOG_DIR": self.tmp.name})
        self.env.start()
        self.saved = sys.excepthook, threading.excepthook
        self.notices = []
        crashlog.install("9.9.9-teste", lambda summary, path: self.notices.append((summary, path)))

    def tearDown(self):
        sys.excepthook, threading.excepthook = self.saved
        crashlog._state.update(notify=None, version="")
        self.env.stop()
        self.tmp.cleanup()

    def log_text(self):
        return "".join(p.read_text(encoding="utf-8") for p in sorted(Path(self.tmp.name).glob("*.log")))

    def test_slot_exceptions_are_logged_and_notified_once(self):
        def boom():
            raise KeyError("slot quebrado")

        with mock.patch.object(sys, "stderr", None):  # executável sem console
            QTimer.singleShot(0, boom)
            QTimer.singleShot(0, boom)
            for _ in range(5):
                APP.processEvents()
        text = self.log_text()
        self.assertEqual(text.count("KeyError: 'slot quebrado'"), 2)
        self.assertIn("OpenPix Studio 9.9.9-teste", text)
        self.assertIn("in boom", text)
        self.assertEqual(len(self.notices), 1)  # o segundo erro cai no intervalo do aviso
        self.assertIn("KeyError", self.notices[0][0])
        self.assertTrue(Path(self.notices[0][1]).is_file())

    def test_thread_exceptions_are_logged(self):
        def work():
            raise ValueError("na thread")

        thread = threading.Thread(target=work, name="trabalho-teste")
        with mock.patch.object(sys, "stderr", None):
            thread.start()
            thread.join()
        text = self.log_text()
        self.assertIn("ValueError: na thread", text)
        self.assertIn("thread trabalho-teste", text)

    def test_daily_file_rolls_over_at_the_size_cap(self):
        with mock.patch.object(crashlog, "MAX_LOG_BYTES", 64), mock.patch.object(sys, "stderr", None):
            for _ in range(3):
                try:
                    raise RuntimeError("x" * 80)
                except RuntimeError:
                    crashlog.handle(*sys.exc_info())
        self.assertEqual(len(list(Path(self.tmp.name).glob("*.log"))), 3)

    def test_unwritable_folder_does_not_raise(self):
        blocker = Path(self.tmp.name) / "arquivo"
        blocker.write_text("não é pasta")
        with mock.patch.dict(os.environ, {"OPENPIXSTUDIO_LOG_DIR": str(blocker / "logs")}), \
                mock.patch.object(sys, "stderr", None):
            try:
                raise RuntimeError("sem onde gravar")
            except RuntimeError:
                self.assertIsNone(crashlog.handle(*sys.exc_info()))


class EngineLoad(unittest.TestCase):
    def setUp(self):
        self.loaded = native.Engine._library

    def tearDown(self):
        native.Engine._library = self.loaded

    def test_missing_library_is_a_friendly_error(self):
        native.Engine._library = None
        missing = Path(tempfile.gettempdir()) / "openpixstudio-nao-existe" / native.NATIVE_LIBRARY.name
        with mock.patch.object(native, "_private_library_copy", return_value=missing):
            with self.assertRaises(native.EngineLoadError) as caught:
                native.Engine()
        self.assertIn("Não foi possível carregar o motor de edição", str(caught.exception))
        hint = "setup-ui.ps1" if sys.platform == "win32" else "tools/openpixstudio.sh setup"
        self.assertIn(hint, str(caught.exception))  # dica do desenvolvimento, do sistema atual
        self.assertTrue(caught.exception.detail)

    def test_other_abi_is_a_friendly_error(self):
        with mock.patch.object(native, "ABI_VERSION", native.ABI_VERSION + 100):
            with self.assertRaises(native.EngineLoadError) as caught:
                native.Engine()
        self.assertIn("outra versão", str(caught.exception))
        self.assertIsInstance(caught.exception, RuntimeError)  # a CLI trata RuntimeError e sai com 1

    def test_main_shows_dialog_and_exits_with_1(self):
        shown = []
        saved = sys.excepthook, threading.excepthook
        error = native.EngineLoadError("Motor ausente.", "OSError: teste")
        with tempfile.TemporaryDirectory(prefix="openpixstudio-log-") as folder, \
                mock.patch.dict(os.environ, {"OPENPIXSTUDIO_LOG_DIR": folder}), \
                mock.patch.object(sys, "argv", ["openpixstudio", "--fresh"]), \
                mock.patch.object(app_main, "QApplication"), \
                mock.patch.object(app_main, "install_translations"), \
                mock.patch.object(app_main, "Engine", side_effect=error), \
                mock.patch.object(app_main, "fatal", side_effect=lambda *a: shown.append(a) or 1):
            try:
                self.assertEqual(app_main.main(), 1)
            finally:
                sys.excepthook, threading.excepthook = saved
            logs = list(Path(folder).glob("*.log"))
            self.assertEqual(len(logs), 1)
            self.assertIn("EngineLoadError", logs[0].read_text(encoding="utf-8"))
        self.assertEqual(shown[0][1], "Motor ausente.")
        self.assertIn("OSError: teste", shown[0][2])


if __name__ == "__main__":
    unittest.main()
