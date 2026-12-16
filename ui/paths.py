"""Source assets and generated files have separate, deterministic locations.

Development output lives outside the checkout. Frozen applications resolve their
bundled resources through PyInstaller's extraction directory instead.
"""
from hashlib import sha256
import os
from pathlib import Path
import sys


PROJECT_ROOT = Path(__file__).resolve().parents[1]
ROOT = Path(getattr(sys, "_MEIPASS", PROJECT_ROOT))
_identity = str(PROJECT_ROOT).replace("\\", "/").lower()
_workspace_key = sha256(_identity.encode("utf-8")).hexdigest()[:12]


def _work_directory() -> Path:
    override = os.environ.get("ALPHAPIX_WORK_DIR")
    if override:
        directory = Path(override).expanduser()
        if not directory.is_absolute():
            raise ValueError("ALPHAPIX_WORK_DIR must be an absolute path outside the project.")
    else:
        if sys.platform == "win32":
            base = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData/Local"))
        elif sys.platform == "darwin":
            base = Path.home() / "Library/Caches"
        else:
            base = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache"))
        directory = base / "AlphaPix/workspaces" / _workspace_key
    directory = directory.resolve()
    if not getattr(sys, "frozen", False) and directory.is_relative_to(PROJECT_ROOT):
        raise ValueError("Alpha Pix generated files must stay outside the source project.")
    return directory


WORK_DIR = _work_directory()
BUILD_DIR = WORK_DIR / "build"
ARTIFACTS_DIR = WORK_DIR / "artifacts"
_library_name = (
    "alphapix_native.dll" if sys.platform == "win32"
    else "alphapix_native.dylib" if sys.platform == "darwin"
    else "alphapix_native.so"
)
NATIVE_LIBRARY = (
    ROOT / _library_name if getattr(sys, "frozen", False)
    else BUILD_DIR / "src/bridge" / _library_name
)


def log_dir() -> Path:
    """Registros de falha (ui/crashlog.py), na pasta de dados do usuário.

    ALPHAPIX_LOG_DIR troca o caminho (testes).
    """
    override = os.environ.get("ALPHAPIX_LOG_DIR")
    if override:
        return Path(override).expanduser()
    if sys.platform == "win32":
        return Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData/Local")) / "AlphaPix/logs"
    if sys.platform == "darwin":
        return Path.home() / "Library/Logs/AlphaPix"
    return Path(os.environ.get("XDG_STATE_HOME", Path.home() / ".local/state")) / "alphapix/logs"


def control_file() -> Path:
    """Porta e senha da janela aberta para `alphapix-cli --bridge` (especificacao/20).

    Fica na pasta do usuário (só ele lê); ALPHAPIX_CONTROL_FILE troca o caminho (testes).
    """
    override = os.environ.get("ALPHAPIX_CONTROL_FILE")
    if override:
        return Path(override).expanduser()
    if sys.platform == "win32":
        base = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData/Local")) / "AlphaPix"
    elif sys.platform == "darwin":
        base = Path.home() / "Library/Application Support/AlphaPix"
    else:
        runtime = os.environ.get("XDG_RUNTIME_DIR")
        base = Path(runtime) / "alphapix" if runtime else Path.home() / ".cache/AlphaPix"
    return base / "control.json"
