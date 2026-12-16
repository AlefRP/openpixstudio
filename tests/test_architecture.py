"""As regras de fronteira do monólito modular: valem na árvore real e pegam violações."""

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import check_architecture  # noqa: E402


def tree(files):
    """Cria uma árvore mínima (src/ e ui/) com os arquivos dados e devolve as violações."""
    with tempfile.TemporaryDirectory(prefix="openpixstudio-arch-") as directory:
        root = Path(directory)
        for layer in check_architecture.ALLOWED:
            (root / "src" / layer).mkdir(parents=True)
        (root / "ui").mkdir()
        for name, text in files.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        return check_architecture.violations(root)


class ArchitectureRules(unittest.TestCase):
    def test_project_respects_its_boundaries(self):
        self.assertEqual(check_architecture.violations(), [])

    def test_native_layers_only_depend_downwards(self):
        self.assertEqual(tree({"src/editor/a.c": '#include "core/px_base.h"\n#include "io/px_io.h"\n'}), [])
        errors = tree({"src/core/a.c": '#include "editor/editor.h"\n', "src/io/b.h": "#include <QtWidgets/QWidget>\n"})
        self.assertEqual(len(errors), 2)
        self.assertIn("src/core/a.c:1", errors[0])

    def test_ui_layers_only_depend_downwards(self):
        allowed = {
            "ui/native.py": "import ctypes\nfrom ui.paths import X\n",
            "ui/paths.py": "X = 1\n",
            "ui/components/canvas.py": "from ui import native\nfrom ui.components.common import a\n",
            "ui/window.py": "from ui.features import install\nfrom ui.components.canvas import Canvas\n",
        }
        self.assertEqual(tree(allowed), [])
        errors = tree({
            "ui/components/canvas.py": "from ui.window import Window\n",
            "ui/dialogs/effects.py": "from ui import features\n",
            "ui/native.py": "from ui.components.canvas import Canvas\n",
        })
        self.assertEqual(len(errors), 3)
        self.assertTrue(all("upper layer" in error for error in errors))

    def test_ui_requires_package_imports_and_a_declared_layer(self):
        errors = tree({
            "ui/native.py": "X = 1\n",
            "ui/components/a.py":"import native\nfrom . import b\n",
            "ui/experimental.py": "X = 1\n",
        })
        self.assertEqual(len(errors), 3)
        self.assertTrue(any("package imports" in error for error in errors))
        self.assertTrue(any("absolute" in error for error in errors))
        self.assertTrue(any("no layer" in error for error in errors))

    def test_only_native_module_touches_the_library(self):
        errors = tree({"ui/features/x.py": "import ctypes\nlib = ctypes.CDLL('a')\nlib.qx_state()\n"})
        self.assertEqual(len(errors), 2)
        self.assertEqual(tree({"ui/native.py": "import ctypes\nlib = ctypes.CDLL('a')\nlib.qx_state()\n"}), [])

    def test_retired_frontend_stays_retired(self):
        self.assertEqual(len(tree({"src/gui/main.c": "int main(void) { return 0; }\n"})), 1)


if __name__ == "__main__":
    unittest.main()
