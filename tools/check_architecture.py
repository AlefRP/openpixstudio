"""Check source boundaries without importing Qt, loading the engine or reading research data.

Monólito modular: cada módulo só enxerga os que estão abaixo dele.

    C       core  <-  io  <-  editor  <-  bridge
    Python  paths, themes  <-  brand, style, native  <-  components  <-  dialogs
            <-  features  <-  window  <-  main

A regra é estrutural (includes e imports); o comportamento é coberto pelos testes.
"""

import ast
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]

# Camadas C: de quais pastas de src/ cada uma pode incluir cabeçalhos.
ALLOWED = {
    "core": {"core"},
    "io": {"core", "io"},
    "editor": {"core", "io", "editor"},
    "bridge": {"core", "io", "editor", "bridge"},
}
FORBIDDEN_INCLUDES = ("knowledge-base", "nuklear", "glfw", "qtwidgets")

# Camadas Python: um módulo importa apenas do mesmo nível ou de níveis menores.
UI_LEVELS = {
    "ui.paths": 0,
    "ui.themes": 0,
    "ui.locale": 0,  # catálogos de texto: dados puros, sem Qt
    "ui.brand": 1,
    "ui.style": 1,
    "ui.native": 1,
    "ui.translations": 1,
    "ui.crashlog": 1,  # registro de falhas (sys.excepthook); só depende de paths
    "ui.components": 2,
    "ui.automation": 2,  # sessão de automação sem janela (CLI, MCP)
    "ui.dialogs": 3,
    "ui.features": 4,
    "ui.window": 5,
    "ui.main": 6,
    "ui.cli": 6,  # entrada da linha de comando (openpixstudio-cli)
    "ui.installer": 6,  # programa à parte: reaproveita marca, tema e barra de título
    "ui.__main__": 6,
}
# Só ui/native.py carrega a biblioteca e conhece os símbolos qx_ da ABI.
NATIVE_ONLY = re.compile(r"\bCDLL\b|\bqx_[a-z_]+")
RETIRED = ("src/gui", "src/app", "src/platform", "third_party/glfw", "third_party/nuklear")


def _native_violations(root):
    errors = []
    for layer, allowed in ALLOWED.items():
        for path in sorted((root / "src" / layer).rglob("*")):
            if path.suffix not in {".c", ".h"}:
                continue
            for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                match = re.match(r'\s*#\s*include\s*[<"]([^>"]+)', line)
                if not match:
                    continue
                include = match[1]
                prefix = include.split("/")[0]
                if (prefix in ALLOWED and prefix not in allowed) or any(
                    token in include.lower() for token in FORBIDDEN_INCLUDES
                ):
                    errors.append(f"{path.relative_to(root).as_posix()}:{lineno}: forbidden dependency {include}")
    return errors


def _ui_module(path, root):
    """Nome pontilhado do módulo: ui/components/canvas.py -> ui.components.canvas."""
    parts = path.relative_to(root).with_suffix("").parts
    return ".".join(parts[:-1] if parts[-1] == "__init__" else parts)


def _ui_level(module):
    """Nível do módulo ou do pacote que o contém; None para o pacote `ui` e para fora dele."""
    while module:
        if module in UI_LEVELS:
            return UI_LEVELS[module]
        module = module.rpartition(".")[0]
    return None


def _imported_modules(tree):
    """(linha, nível relativo, módulo) de cada import; `from ui import brand` conta como ui.brand."""
    for node in ast.walk(tree):
        if isinstance(node, ast.Import):
            for alias in node.names:
                yield node.lineno, 0, alias.name
        elif isinstance(node, ast.ImportFrom):
            if node.module == "ui":
                for alias in node.names:
                    yield node.lineno, node.level, f"ui.{alias.name}"
            else:
                yield node.lineno, node.level, node.module or ""


def _ui_violations(root):
    errors = []
    top_level = {p.stem for p in (root / "ui").glob("*.py")} | {"components", "features", "dialogs"}
    for path in sorted((root / "ui").rglob("*.py")):
        where = path.relative_to(root).as_posix()
        source = path.read_text(encoding="utf-8")
        try:
            tree = ast.parse(source, filename=str(path))
        except SyntaxError as error:
            errors.append(f"{where}:{error.lineno}: {error.msg}")
            continue
        module = _ui_module(path, root)
        level = _ui_level(module)
        if level is None and module != "ui":
            errors.append(f"{where}: module {module} has no layer in UI_LEVELS")
        for lineno, relative, imported in _imported_modules(tree):
            if relative:
                errors.append(f"{where}:{lineno}: use absolute ui.* imports")
            elif imported.split(".")[0] in top_level or "knowledge_base" in imported:
                errors.append(f"{where}:{lineno}: use package imports, not {imported}")
            elif imported.startswith("ui."):
                target = _ui_level(imported)
                if target is None:
                    errors.append(f"{where}:{lineno}: {imported} has no layer in UI_LEVELS")
                elif level is not None and target > level:
                    errors.append(f"{where}:{lineno}: {module} must not depend on {imported} (upper layer)")
        if module != "ui.native":
            for lineno, line in enumerate(source.splitlines(), 1):
                if NATIVE_ONLY.search(line.split("#")[0]):
                    errors.append(f"{where}:{lineno}: only ui/native.py talks to the native library")
    return errors


def violations(root=ROOT):
    errors = _native_violations(root) + _ui_violations(root)
    for old in RETIRED:
        if (root / old).exists():
            errors.append(f"{old}: retired frontend must not return")
    return errors


if __name__ == "__main__":
    failures = violations()
    print("\n".join(failures) if failures else "Architecture boundaries: OK")
    sys.exit(bool(failures))
