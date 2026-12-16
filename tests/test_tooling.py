"""Condutor único: `tools/openpixstudio.py` e `ui/paths.py` resolvem a mesma área externa,
e os envoltórios dos três sistemas não repetem lógica nenhuma.

O condutor roda no Python do sistema (é ele quem cria o ambiente virtual), então não
pode importar `ui`. Os dois cálculos vivem separados de propósito; estes testes são o
que impede que eles se afastem — um build num lugar e uma biblioteca procurada noutro.
"""

import importlib.util
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from ui import paths  # noqa: E402


def conductor():
    """Carrega tools/openpixstudio.py como módulo (não é pacote nem está no sys.path)."""
    spec = importlib.util.spec_from_file_location("openpixstudio_tools", ROOT / "tools/openpixstudio.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


# Envoltórios finos: só acham o Python (ou o PowerShell) e repassam os argumentos.
WRAPPERS = ("tools/openpixstudio.ps1", "tools/openpixstudio.sh", "tools/setup-ui.ps1", "tools/run-ui.ps1",
            "tools/run-cli.ps1", "tools/package-ui.ps1", "tools/check.ps1", "tools/bench.ps1",
            "tools/workspace-paths.ps1", "tools/workspace-paths.sh",
            "open-pix-studio.cmd", "open-pix-studio-cli.cmd", "open-pix-studio.sh", "open-pix-studio-cli.sh",
            "build-package.sh")
# Na raiz, cada tarefa tem o mesmo par nos dois lados: (Windows, Linux e macOS, comando).
ROOT_PAIRS = (("open-pix-studio.cmd", "open-pix-studio.sh", "run"),
              ("open-pix-studio-cli.cmd", "open-pix-studio-cli.sh", "cli"),
              ("build-installer.cmd", "build-package.sh", "package"))
# Marcas de lógica de verdade: nenhuma pode aparecer num envoltório.
LOGIC = ("cmake", "ctest", "pip install", "PyInstaller", "-m venv", "unittest", "hdiutil")


class Workspace(unittest.TestCase):
    def setUp(self):
        self.tools = conductor().Workspace()

    def test_same_work_directory(self):
        self.assertEqual(self.tools.work, paths.WORK_DIR)
        self.assertEqual(self.tools.build, paths.BUILD_DIR)
        self.assertEqual(self.tools.artifacts, paths.ARTIFACTS_DIR)

    def test_same_native_library(self):
        """O condutor compila onde a interface procura."""
        self.assertEqual(self.tools.library.name, paths.NATIVE_LIBRARY.name)
        if not getattr(sys, "frozen", False):
            self.assertEqual(self.tools.library, paths.NATIVE_LIBRARY)

    def test_generated_files_stay_outside_the_project(self):
        self.assertFalse(self.tools.work.is_relative_to(ROOT))


class Wrappers(unittest.TestCase):
    def test_every_wrapper_only_delegates(self):
        for name in WRAPPERS:
            path = ROOT / name
            with self.subTest(name):
                self.assertTrue(path.exists(), name)
                text = path.read_text(encoding="utf-8")
                self.assertIn("openpixstudio", text.lower())
                for marker in LOGIC:
                    self.assertNotIn(marker, text, f"{name}: lógica repetida ({marker.strip()})")

    def test_the_three_systems_have_an_entry_point(self):
        """Comandos gerais (setup, check, bench, paths) entram pelo mesmo lugar nos dois lados."""
        self.assertTrue((ROOT / "tools/openpixstudio.ps1").exists())  # Windows
        self.assertTrue((ROOT / "tools/openpixstudio.sh").exists())  # Linux e macOS
        self.assertFalse((ROOT / "openpixstudio").exists(), "a raiz guarda só os scripts por tarefa")

    def test_every_task_on_the_root_has_a_script_on_both_sides(self):
        """Quem abre o Windows acha o mesmo na raiz no Linux e no macOS."""
        for windows, posix, command in ROOT_PAIRS:
            with self.subTest(command):
                self.assertTrue((ROOT / windows).exists(), windows)
                script = ROOT / posix
                self.assertTrue(script.exists(), posix)
                body = script.read_text(encoding="utf-8")
                self.assertIn(f" {command} ", body)  # chama o comando certo do condutor
                self.assertIn('"$@"', body)  # e repassa os argumentos intactos

    def test_the_conductor_knows_every_command_the_docs_promise(self):
        commands = conductor().COMMANDS
        for name in ("setup", "run", "cli", "check", "bench", "package", "paths"):
            self.assertIn(name, commands)


if __name__ == "__main__":
    unittest.main()
