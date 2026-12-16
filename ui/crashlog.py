"""Registro de falhas: uma exceção não tratada vira arquivo, não some.

O aplicativo empacotado não tem console: sem este módulo, um erro num slot do Qt
(o PySide6 6.12 entrega ao `sys.excepthook` e segue rodando) ou na carga do motor
desapareceria sem rastro. `install` troca `sys.excepthook` e `threading.excepthook`
por um gancho que grava o traceback em `paths.log_dir()` (um arquivo por dia, com
teto de tamanho), ecoa no stderr quando ele existe e avisa a interface uma vez por
intervalo, sem abrir uma janela por exceção.
"""

import datetime
import platform
import sys
import threading
import time
import traceback

from ui.paths import log_dir

MAX_LOG_BYTES = 1 << 20  # por arquivo; passou disso, o dia continua em openpixstudio-AAAAMMDD-1.log...
MAX_FILES_PER_DAY = 8
NOTIFY_INTERVAL = 30.0  # segundos entre dois avisos à interface

_state = {"version": "", "notify": None, "last_notice": float("-inf")}


def _log_path(now):
    directory = log_dir()
    directory.mkdir(parents=True, exist_ok=True)
    stem = f"openpixstudio-{now:%Y%m%d}"
    for n in range(MAX_FILES_PER_DAY):
        path = directory / (f"{stem}.log" if n == 0 else f"{stem}-{n}.log")
        if not path.exists() or path.stat().st_size < MAX_LOG_BYTES:
            return path
    return None  # o dia já encheu: não grava mais (o eco no stderr continua)


def report(exc_type, exc, tb, where="principal"):
    """Texto do registro de uma exceção, com versão, sistema e linha de execução."""
    now = datetime.datetime.now()
    header = (f"=== {now:%Y-%m-%d %H:%M:%S} · OpenPix Studio {_state['version']} · "
              f"{platform.platform()} · Python {platform.python_version()} · thread {where}\n")
    return header + "".join(traceback.format_exception(exc_type, exc, tb)) + "\n"


def write(text):
    """Acrescenta `text` ao registro do dia; devolve o caminho, ou None se não gravou."""
    try:
        path = _log_path(datetime.datetime.now())
        if path is None:
            return None
        with open(path, "a", encoding="utf-8") as stream:
            stream.write(text)
        return path
    except OSError:
        return None  # disco cheio ou pasta sem permissão: não pode virar outra exceção


def record(exc_type, exc, tb, where="principal"):
    """Grava no registro e ecoa no stderr (quando existe), sem avisar a interface.
    Para defeitos já tratados na fronteira (servidores de automação). Nunca levanta."""
    text = report(exc_type, exc, tb, where)
    path = write(text)
    stream = sys.stderr  # None no executável sem console
    if stream is not None:
        try:
            stream.write(text)
            stream.flush()
        except (OSError, ValueError):
            pass
    return path


def handle(exc_type, exc, tb, where="principal"):
    """Grava, ecoa e avisa. Nunca levanta: é o último recurso do processo."""
    path = record(exc_type, exc, tb, where)
    notify = _state["notify"]
    now = time.monotonic()
    if notify is not None and now - _state["last_notice"] >= NOTIFY_INTERVAL:
        _state["last_notice"] = now
        try:
            notify(f"{exc_type.__name__}: {exc}", path)
        except Exception:  # noqa: BLE001 — o aviso falhar não pode derrubar o gancho
            pass
    return path


def _hook(exc_type, exc, tb):
    if issubclass(exc_type, KeyboardInterrupt):
        sys.__excepthook__(exc_type, exc, tb)
        return
    handle(exc_type, exc, tb)


def _thread_hook(args):
    if args.exc_type is SystemExit:
        return
    name = args.thread.name if args.thread is not None else "?"
    handle(args.exc_type, args.exc_value, args.exc_traceback, name)


def install(version, notify=None):
    """Liga o registro para o processo. `notify(resumo, caminho)` é chamado na thread
    da exceção, no máximo uma vez a cada NOTIFY_INTERVAL segundos."""
    _state["version"] = version
    _state["notify"] = notify
    _state["last_notice"] = float("-inf")
    sys.excepthook = _hook
    threading.excepthook = _thread_hook
