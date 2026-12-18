"""Salvamento para recuperação (especificacao/19).

A cada intervalo, cada documento alterado desde a última cópia é gravado como
.opx numa pasta da área de dados do usuário, sem mudar o caminho nem o estado
"alterado" do documento (o motor grava; aqui só o agendamento e o índice).
Cada execução do programa tem um índice próprio e uma trava (QLockFile): ao
abrir, cópias de execuções que terminaram sem fechar os documentos (queda,
falta de energia) são oferecidas para recuperar. Documento salvo ou fechado
apaga a própria cópia; sem pasta (janelas de teste), nada é gravado.
"""

import json
import os
import time
import uuid
from pathlib import Path

from PySide6.QtCore import QLockFile, QObject, QStandardPaths, QTimer
from PySide6.QtWidgets import QApplication, QMessageBox
from ui.translations import tr

DEFAULT_MINUTES = 2
MAX_MINUTES = 60
SETTINGS_KEY = "autosave_minutes"


def recovery_dir():
    base = QStandardPaths.writableLocation(QStandardPaths.StandardLocation.AppDataLocation)
    return Path(base) / "recuperacao"


def _write_json(path, data):
    """Troca atômica: um índice pela metade nunca substitui o anterior."""
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(data, ensure_ascii=False, indent=1), encoding="utf-8")
    os.replace(temporary, path)


def _read_json(path):
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return data if isinstance(data, dict) else {}


class Recovery(QObject):
    def __init__(self, window, folder=None, minutes=DEFAULT_MINUTES):
        super().__init__(window)
        self.window = window
        self.folder = None
        self.run = uuid.uuid4().hex[:12]
        self.lock = None
        self.saved = {}  # id da sessão → serial do histórico já copiado
        self.entries = {}  # nome do arquivo → {"session", "name", "path", "time"}
        self.minutes = 0
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.save_now)
        window.stateRefreshed.connect(self._prune)
        self.set_folder(folder)
        self.set_interval(minutes)

    # ---- pasta e intervalo ----

    def set_folder(self, folder):
        self._release()
        self.folder = Path(folder) if folder else None
        if self.folder:
            self.folder.mkdir(parents=True, exist_ok=True)
            self.lock = QLockFile(str(self.folder / f"{self.run}.lock"))
            self.lock.setStaleLockTime(0)  # só o processo vivo segura a trava
            self.lock.tryLock(0)
        self.set_interval(self.minutes)

    def set_interval(self, minutes):
        self.minutes = max(0, min(MAX_MINUTES, int(minutes)))
        if self.minutes and self.folder:
            self.timer.start(self.minutes * 60_000)
        else:
            self.timer.stop()

    def _index(self):
        return self.folder / f"{self.run}.json"

    # ---- cópias desta execução ----

    def save_now(self):
        """Copia os documentos alterados desde a última cópia; devolve quantos gravou."""
        if not self.folder:
            return 0
        engine = self.window.engine
        written = 0
        for index, session in enumerate(engine.state()["sessions"]):
            if not session["dirty"] or self.saved.get(session["id"]) == session["serial"]:
                continue
            name = f"{self.run}-{session['id']}.opx"
            if engine.call("save_recovery", index, str(self.folder / name)):
                self.saved[session["id"]] = session["serial"]
                self.entries[name] = {"session": session["id"], "name": session["name"], "path": session["path"],
                                      "time": time.time()}
                written += 1
        if written:
            _write_json(self._index(), {"run": self.run, "documents": self.entries})
        return written

    def _prune(self, state=None):
        """Apaga a cópia de quem foi salvo ou fechado (chamado a cada atualização: só olha o disco se preciso)."""
        if not self.folder or not self.saved:
            return
        state = state or self.window.data
        dirty = {session["id"] for session in state.get("sessions", []) if session["dirty"]}
        gone = [session for session in self.saved if session not in dirty]
        if not gone:
            return
        for session in gone:
            del self.saved[session]
            for name in [n for n, entry in self.entries.items() if entry["session"] == session]:
                del self.entries[name]
                (self.folder / name).unlink(missing_ok=True)
        _write_json(self._index(), {"run": self.run, "documents": self.entries})

    def _release(self):
        """Fim normal: sem documentos pendentes, o índice e a trava desta execução saem."""
        if not self.folder:
            return
        if not self.entries:
            self._index().unlink(missing_ok=True)
        if self.lock is not None:
            self.lock.unlock()
            self.lock = None

    # ---- execuções anteriores ----

    def orphans(self):
        """Cópias de execuções que não estão mais rodando: [(índice, entrada)] em ordem de horário."""
        if not self.folder:
            return []
        found = []
        for index in sorted(self.folder.glob("*.json")):
            run = index.stem
            if run == self.run:
                continue
            lock = QLockFile(str(self.folder / f"{run}.lock"))
            lock.setStaleLockTime(0)
            if not lock.tryLock(0):
                continue  # outra janela do programa ainda está aberta
            lock.unlock()
            documents = _read_json(index).get("documents", {})
            for name, entry in documents.items():
                if isinstance(entry, dict) and Path(name).name == name and (self.folder / name).is_file():
                    found.append((index, name, entry))
            if not documents:
                self._forget(index)
        return sorted(found, key=lambda item: item[2].get("time", 0))

    def _forget(self, index):
        for name in _read_json(index).get("documents", {}):
            if Path(name).name == name:
                (self.folder / name).unlink(missing_ok=True)
        index.unlink(missing_ok=True)
        (self.folder / f"{index.stem}.lock").unlink(missing_ok=True)

    def recover(self, orphans):
        """Abre as cópias como documentos alterados e apaga os arquivos antigos; devolve quantos abriu."""
        opened = 0
        engine = self.window.engine
        for _, name, entry in orphans:
            if engine.call("open_recovery", str(self.folder / name), str(entry.get("path") or ""),
                           str(entry.get("name") or "")):
                opened += 1
        for index in {index for index, _, _ in orphans}:
            self._forget(index)
        self.window.refresh()
        return opened

    def discard(self, orphans):
        for index in {index for index, _, _ in orphans}:
            self._forget(index)

    def offer(self):
        """Pergunta ao abrir o programa; "Depois" deixa as cópias para a próxima vez."""
        orphans = self.orphans()
        if not orphans:
            return
        names = "\n".join(f"• {entry.get('name') or name}" for _, name, entry in orphans[:12])
        box = QMessageBox(self.window)
        box.setWindowTitle(tr("Recuperar documentos"))
        box.setIcon(QMessageBox.Icon.Question)
        box.setText(tr("O OpenPix Studio foi fechado sem salvar estes documentos. Recuperar as cópias automáticas?"))
        box.setInformativeText(names + ("\n…" if len(orphans) > 12 else ""))
        recover = box.addButton(tr("Recuperar"), QMessageBox.ButtonRole.AcceptRole)
        discard = box.addButton(tr("Descartar"), QMessageBox.ButtonRole.DestructiveRole)
        box.addButton(tr("Depois"), QMessageBox.ButtonRole.RejectRole)
        recover.setObjectName("primary")
        box.setDefaultButton(recover)
        box.exec()
        if box.clickedButton() is recover:
            self.recover(orphans)
        elif box.clickedButton() is discard:
            self.discard(orphans)


def install(window):
    folder = recovery_dir() if window.restore else None
    minutes = window.settings.value(SETTINGS_KEY, DEFAULT_MINUTES, type=int) if window.restore else DEFAULT_MINUTES
    window.recovery = Recovery(window, folder, minutes)
    app = QApplication.instance()
    if app is not None:
        app.aboutToQuit.connect(window.recovery._release)
    if folder:
        QTimer.singleShot(0, window.recovery.offer)
