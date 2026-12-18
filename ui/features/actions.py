"""Ações e lote (especificacao/31).

Uma ação é uma lista de passos `{"id", "params"}` do catálogo de automação — o mesmo
formato dos roteiros de `openpixstudio-cli run --script` e `batch --script`. Aqui ficam a
gravação (os comandos e efeitos confirmados na janela viram passos), a janela Ações
(criar, gravar, editar, executar, importar e exportar) e o Lote (a ação em cada imagem de
uma pasta, num motor à parte, um arquivo por volta do laço de eventos).

As ações ficam em `acoes.json` na pasta de dados do usuário; sem pasta (janelas de
teste), só na memória.
"""

import json
import os
from pathlib import Path

from PySide6.QtCore import QObject, QTimer, Signal
from PySide6.QtWidgets import (
    QComboBox,
    QDialog,
    QFileDialog,
    QGridLayout,
    QHBoxLayout,
    QInputDialog,
    QLabel,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QMenu,
    QMessageBox,
    QPlainTextEdit,
    QProgressBar,
    QPushButton,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.automation.batch import OUTPUT_FORMATS, input_files, output_path, process
from ui.automation.commands.common import CURVE_CHANNELS, hex_color
from ui.automation.schema import CommandError, validate
from ui.automation.session import AutomationSession
from ui.brand import APP_NAME
from ui.features.libraries import library_dir

ACTIONS_FILE = "acoes.json"
MAX_ACTIONS = 200
MAX_STEPS = 500
NAME_MAX = 60
FORMAT_LABELS = {"png": "PNG", "jpg": "JPEG", "tif": "TIFF", "bmp": "BMP", "tga": "TGA", "psd": "PSD (camadas)",
                 "pcx": "PCX", "wbmp": "WBMP", "pbm": "PBM", "pgm": "PGM", "ppm": "PPM", "pnm": "PNM", "pam": "PAM",
                 "pfm": "PFM", "hdr": "Radiance HDR", "pic": "Radiance HDR", "pxr": "Pixar", "cin": "Cineon",
                 "dpx": "DPX", "opx": "Projeto .opx"}


def clean_steps(data):
    """Passos de um JSON (lista ou {"steps": [...]}) com a forma certa; ValueError com o motivo."""
    steps = data.get("steps") if isinstance(data, dict) else data
    if not isinstance(steps, list):
        raise ValueError("use uma lista de passos [{\"id\": ..., \"params\": {...}}] ou {\"steps\": [...]}")
    if len(steps) > MAX_STEPS:
        raise ValueError(f"no máximo {MAX_STEPS} passos")
    out = []
    for index, step in enumerate(steps, 1):
        if not isinstance(step, dict) or not isinstance(step.get("id"), str) or set(step) - {"id", "params"}:
            raise ValueError(f"passo {index}: use {{\"id\": ..., \"params\": {{...}}}}")
        params = step.get("params", {})
        if not isinstance(params, dict):
            raise ValueError(f"passo {index}: `params` precisa ser um objeto")
        out.append({"id": step["id"], "params": params})
    return out


class ActionStore(QObject):
    """As ações e o arquivo delas; `changed` avisa a janela Ações."""

    changed = Signal()

    def __init__(self, folder=None, parent=None):
        super().__init__(parent)
        self.path = Path(folder) / ACTIONS_FILE if folder else None
        self.actions = []
        self.load_error = ""
        if self.path:
            self.load()

    def load(self):
        try:
            data = json.loads(self.path.read_text(encoding="utf-8"))
        except FileNotFoundError:
            return
        except (OSError, ValueError) as error:
            self.load_error = f"{self.path.name}: {error}"
            return
        entries = data.get("actions") if isinstance(data, dict) else None
        for entry in entries if isinstance(entries, list) else []:
            if not isinstance(entry, dict) or not isinstance(entry.get("name"), str):
                continue
            try:
                steps = clean_steps(entry.get("steps", []))
            except ValueError:
                continue
            self.actions.append({"name": entry["name"][:NAME_MAX] or tr("Ação"), "steps": steps})
            if len(self.actions) >= MAX_ACTIONS:
                break

    def save(self):
        self.changed.emit()
        if not self.path:
            return
        self.path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.path.with_name(self.path.name + ".tmp")
        temporary.write_text(json.dumps({"version": 1, "actions": self.actions}, ensure_ascii=False, indent=1),
                             encoding="utf-8")
        os.replace(temporary, self.path)

    def unique_name(self, wanted):
        names = {a["name"] for a in self.actions}
        name, number = wanted[:NAME_MAX] or tr("Ação"), 2
        while name in names:
            name = f"{wanted[:NAME_MAX - 4]} {number}"
            number += 1
        return name

    def add(self, name, steps=()):
        if len(self.actions) >= MAX_ACTIONS:
            return -1
        self.actions.append({"name": self.unique_name(name), "steps": [dict(s) for s in steps]})
        self.save()
        return len(self.actions) - 1


class Recorder(QObject):
    """Grava na ação `target` o que for confirmado na janela."""

    changed = Signal()

    def __init__(self, window, store):
        super().__init__(window)
        self.window = window
        self.store = store
        self.target = None
        self._native = None

    @property
    def active(self):
        return self.target is not None

    def start(self, index):
        self.target = index
        self.changed.emit()

    def stop(self):
        self.target = None
        self.changed.emit()

    def record(self, command_id, params=None):
        if self.target is None or not 0 <= self.target < len(self.store.actions):
            return
        steps = self.store.actions[self.target]["steps"]
        if len(steps) >= MAX_STEPS:
            return
        steps.append({"id": command_id, "params": dict(params or {})})
        self.store.save()
        self.changed.emit()

    def native_map(self):
        """CMD do motor → comando de automação sem parâmetros (montado uma vez)."""
        if self._native is None:
            session = AutomationSession(self.window.engine, live=True)
            self._native = {c.native: c.id for c in session._commands.values() if c.native is not None and not c.params}
        return self._native

    # ---- ganchos da janela ----

    def after_command(self, cmd, before):
        """window.run: comando do motor que mudou o histórico."""
        if self.active and cmd in self.native_map() and _marker(self.window.data) != before:
            self.record(self.native_map()[cmd])

    def after_resize(self, canvas, width, height):
        if self.active:
            self.record("image.canvas_size" if canvas else "image.resize", {"width": width, "height": height})

    def after_effect(self, info, values, curves=None):
        """Diálogo de efeito confirmado: valores do motor → parâmetros do comando `effect.<id>`."""
        if not self.active:
            return
        params = {}
        for param in info["params"]:
            if param["id"] not in values:
                continue
            value = values[param["id"]]
            if param["type"] == "choice":
                choices = param["choices"].split("|")
                params[param["id"]] = choices[max(0, min(len(choices) - 1, int(round(value))))]
            elif param["type"] == "bool":
                params[param["id"]] = bool(value)
            elif param["type"] == "color":
                v = int(value)
                params[param["id"]] = hex_color(((v >> 16) & 255, (v >> 8) & 255, v & 255))
            elif param["type"] == "int":
                params[param["id"]] = int(round(value))
            else:
                params[param["id"]] = round(float(value), 4)
        if curves:
            params["curves"] = {CURVE_CHANNELS[c]: [[round(x, 4), round(y, 4)] for x, y in points]
                                for c, points in enumerate(curves[:len(CURVE_CHANNELS)])}
        self.record(f"effect.{info['id']}", params)


def _marker(state):
    doc = state.get("doc")
    return (doc["id"], len(doc["history"]), doc["history_index"]) if doc else None


def describe(session, step):
    """Uma linha para a lista de passos: o rótulo do comando e os parâmetros."""
    try:
        command = session.command(step["id"])
        label, names = command.label, {p.name: p.description for p in command.params}
    except CommandError:
        label, names = f"{step['id']} (desconhecido)", {}
    params = step.get("params") or {}
    if not params:
        return label
    parts = []
    for key, value in params.items():
        name = names.get(key) or key
        if len(name) > 24:
            name = key
        if isinstance(value, (dict, list)):
            value = "…"
        elif isinstance(value, bool):
            value = "sim" if value else "não"
        elif isinstance(value, float):
            value = f"{value:g}".replace(".", ",")
        parts.append(f"{name} {value}")
    text = ", ".join(parts)
    return f"{label} — {text if len(text) < 70 else text[:67] + '…'}"


def check_steps(session, steps):
    """Confere ids e parâmetros no catálogo; devolve a lista com erro do primeiro passo ruim."""
    for index, step in enumerate(steps, 1):
        try:
            validate(session.command(step["id"]), step.get("params"))
        except CommandError as error:
            raise ValueError(f"passo {index} ({step['id']}): {error}") from None


def run_steps(window, steps):
    """Executa os passos no documento da janela; devolve (ok, mensagem)."""
    if not window._resolve_transform():
        return False, tr("Conclua a transformação antes de executar a ação.")
    session = AutomationSession(window.engine, live=True)
    try:
        result = session.batch(steps, stop_on_error=True)
    finally:
        window.refresh()
    if result["ok"]:
        return True, f"{len(steps)} passo{'s' if len(steps) != 1 else ''} executado{'s' if len(steps) != 1 else ''}."
    bad = next(r for r in result["results"] if not r["ok"])
    return False, tr("Passo {n} ({id}): {erro}").format(
        n=bad["step"] + 1, id=bad.get("id", "?"), erro=bad["error"])


# ---------------------------------------------------------------------------
# Janela Ações
# ---------------------------------------------------------------------------


def _button(text, slot, tip=None):
    button = QPushButton(text)
    button.setAutoDefault(False)
    button.clicked.connect(slot)
    if tip:
        button.setToolTip(tip)
    return button


class ActionsDialog(QDialog):
    def __init__(self, window, store, recorder):
        super().__init__(window)
        self.window = window
        self.store = store
        self.recorder = recorder
        self.session = AutomationSession(window.engine, live=True)  # só para rótulos e conferência
        self.setWindowTitle(tr("Ações"))
        self.setModal(False)
        self.setMinimumSize(640, 380)
        self.resize(700, 440)
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        outer.setSpacing(0)

        body = QWidget()
        grid = QGridLayout(body)
        grid.setContentsMargins(16, 14, 16, 12)
        grid.setHorizontalSpacing(14)
        grid.setVerticalSpacing(8)
        title = QLabel(tr("AÇÕES"))
        title.setObjectName("groupTitle")
        grid.addWidget(title, 0, 0)
        self.steps_title = QLabel(tr("PASSOS"))
        self.steps_title.setObjectName("groupTitle")
        grid.addWidget(self.steps_title, 0, 1)
        self.list = QListWidget()
        self.list.setAccessibleName(tr("Ações"))
        self.list.currentRowChanged.connect(self._show_steps)
        self.list.itemDoubleClicked.connect(lambda _: self.run_current())
        grid.addWidget(self.list, 1, 0)
        self.steps = QListWidget()
        self.steps.setAccessibleName(tr("Passos da ação"))
        grid.addWidget(self.steps, 1, 1)
        grid.setColumnStretch(0, 2)
        grid.setColumnStretch(1, 3)
        grid.setRowStretch(1, 1)

        left = QHBoxLayout()
        left.setSpacing(6)
        left.addWidget(_button(tr("Nova"), self.new_action, tr("Nova ação vazia")))
        more = QPushButton(tr("Mais"))
        more.setAutoDefault(False)
        menu = QMenu(more)
        menu.addAction(tr("Duplicar"), self.duplicate)
        menu.addAction(tr("Renomear…"), self.rename)
        menu.addAction(tr("Excluir…"), self.delete)
        menu.addSeparator()
        menu.addAction(tr("Importar…"), self.import_file)
        menu.addAction(tr("Exportar…"), self.export_file)
        more.setMenu(menu)
        self.more_menu = menu  # testes
        left.addWidget(more)
        left.addStretch(1)
        grid.addLayout(left, 2, 0)
        right = QHBoxLayout()
        right.setSpacing(6)
        self.record_button = _button("Gravar", self.toggle_record,
                                     tr("Grava os comandos, ajustes e filtros confirmados na janela"))
        right.addWidget(self.record_button)
        right.addWidget(_button(tr("Editar…"), self.edit_json, tr("Os passos em JSON, como nos roteiros da linha de comando")))
        right.addWidget(_button("↑", lambda: self.move_step(-1), tr("Subir o passo")))
        right.addWidget(_button("↓", lambda: self.move_step(1), tr("Descer o passo")))
        right.addWidget(_button("Remover", self.remove_step, tr("Remover o passo escolhido")))
        right.addStretch(1)
        grid.addLayout(right, 2, 1)
        self.note = QLabel()
        self.note.setObjectName("settingHelp")
        self.note.setWordWrap(True)
        grid.addWidget(self.note, 3, 0, 1, 2)
        outer.addWidget(body, 1)

        footer = QWidget()
        footer.setObjectName("dialogFooter")
        row = QHBoxLayout(footer)
        row.setContentsMargins(16, 10, 16, 10)
        row.setSpacing(8)
        row.addStretch(1)
        row.addWidget(_button("Lote…", self.open_batch, tr("Executa a ação em todas as imagens de uma pasta")))
        self.run_button = QPushButton(tr("Executar"))
        self.run_button.setObjectName("primary")
        self.run_button.clicked.connect(self.run_current)
        row.addWidget(self.run_button)
        outer.addWidget(footer)
        self.run_button.setDefault(True)

        store.changed.connect(self.reload)
        recorder.changed.connect(self._sync_record)
        self.reload()
        if store.actions:
            self.list.setCurrentRow(0)
        if store.load_error:
            self.note.setText(tr("O arquivo de ações não pôde ser lido ({erro}); ele só será "
                                 "regravado quando você mudar uma ação.").format(erro=store.load_error))

    # ---- lista ----

    def current(self):
        row = self.list.currentRow()
        return row if 0 <= row < len(self.store.actions) else None

    def reload(self):
        row = self.list.currentRow()
        self.list.blockSignals(True)
        self.list.clear()
        for index, action in enumerate(self.store.actions):
            marker = " ●" if self.recorder.target == index else ""
            self.list.addItem(QListWidgetItem(f"{action['name']}{marker}"))
        self.list.blockSignals(False)
        if self.store.actions:
            self.list.setCurrentRow(max(0, min(row, len(self.store.actions) - 1)))
        self._show_steps()

    def _show_steps(self, *_):
        index = self.current()
        keep = self.steps.currentRow()
        self.steps.clear()
        if index is None:
            self.steps_title.setText(tr("PASSOS"))
            self._sync_record()
            return
        steps = self.store.actions[index]["steps"]
        self.steps_title.setText(tr("PASSOS · {n}").format(n=len(steps)))
        for number, step in enumerate(steps, 1):
            item = QListWidgetItem(f"{number}. {describe(self.session, step)}")
            item.setToolTip(json.dumps(step, ensure_ascii=False))
            self.steps.addItem(item)
        if steps:
            self.steps.setCurrentRow(max(0, min(keep, len(steps) - 1)))
        self._sync_record()

    def _sync_record(self):
        recording = self.recorder.active
        self.record_button.setText("Parar" if recording else "Gravar")
        self.record_button.setObjectName("primary" if recording else "")
        self.record_button.style().unpolish(self.record_button)
        self.record_button.style().polish(self.record_button)
        index = self.current()
        self.record_button.setEnabled(recording or index is not None)
        self.run_button.setEnabled(index is not None and bool(self.store.actions[index]["steps"]) and not recording)
        if recording:
            name = self.store.actions[self.recorder.target]["name"]
            self.note.setText(tr("Gravando em “{nome}”: comandos, ajustes, filtros, tamanho da imagem e "
                                 "consulta de cores confirmados na janela viram passos. Pinceladas e "
                                 "seleções à mão não são gravadas.").format(nome=name))
        elif not self.store.load_error:
            self.note.setText(tr("Executar aplica os passos ao documento aberto; Lote, a cada imagem de uma pasta."))

    def new_action(self):
        name, ok = QInputDialog.getText(self, tr("Nova ação"), tr("Nome:"), text=self.store.unique_name(tr("Ação")))
        if not ok:
            return
        index = self.store.add(name.strip() or tr("Ação"))
        if index < 0:
            QMessageBox.warning(self, APP_NAME, tr("No máximo {n} ações.").format(n=MAX_ACTIONS))
            return
        self.list.setCurrentRow(index)

    def duplicate(self):
        index = self.current()
        if index is None:
            return
        source = self.store.actions[index]
        new = self.store.add(source["name"] + tr(" cópia"), source["steps"])
        if new >= 0:
            self.list.setCurrentRow(new)

    def rename(self):
        index = self.current()
        if index is None:
            return
        name, ok = QInputDialog.getText(self, tr("Renomear ação"), tr("Nome:"), text=self.store.actions[index]["name"])
        name = name.strip()[:NAME_MAX]
        if ok and name and name != self.store.actions[index]["name"]:
            self.store.actions[index]["name"] = self.store.unique_name(name)
            self.store.save()

    def delete(self):
        index = self.current()
        if index is None:
            return
        name = self.store.actions[index]["name"]
        if QMessageBox.question(self, APP_NAME, tr("Excluir a ação “{nome}”?").format(nome=name)) \
                != QMessageBox.StandardButton.Yes:
            return
        if self.recorder.target == index:
            self.recorder.stop()
        elif self.recorder.target is not None and self.recorder.target > index:
            self.recorder.target -= 1
        del self.store.actions[index]
        self.store.save()

    # ---- passos ----

    def toggle_record(self):
        if self.recorder.active:
            self.recorder.stop()
            self.window.statusBar().showMessage(tr("Gravação da ação encerrada."), 6000)
        else:
            index = self.current()
            if index is not None:
                self.recorder.start(index)
        self.reload()

    def move_step(self, delta):
        index, row = self.current(), self.steps.currentRow()
        if index is None or row < 0:
            return
        steps = self.store.actions[index]["steps"]
        target = row + delta
        if 0 <= target < len(steps):
            steps[row], steps[target] = steps[target], steps[row]
            self.store.save()
            self.steps.setCurrentRow(target)

    def remove_step(self):
        index, row = self.current(), self.steps.currentRow()
        if index is None or row < 0:
            return
        del self.store.actions[index]["steps"][row]
        self.store.save()

    def edit_json(self):
        index = self.current()
        if index is None:
            return
        steps = edit_steps_dialog(self, self.session, self.store.actions[index]["name"],
                                  self.store.actions[index]["steps"])
        if steps is not None:
            self.store.actions[index]["steps"] = steps
            self.store.save()

    # ---- execução e arquivos ----

    def run_current(self):
        index = self.current()
        if index is None or self.recorder.active:
            return
        action = self.store.actions[index]
        ok, message = run_steps(self.window, action["steps"])
        if ok:
            self.window.statusBar().showMessage(
                tr("Ação “{nome}”: {mensagem}").format(nome=action["name"], mensagem=message), 8000)
        else:
            QMessageBox.warning(self, APP_NAME,
                                tr("A ação “{nome}” parou.").format(nome=action["name"])
                                + f"\n\n{message}")

    def import_file(self):
        path, _ = QFileDialog.getOpenFileName(self, tr("Importar ação"), "", tr("Ações e roteiros (*.json)"))
        if path:
            self.import_path(path)

    def import_path(self, path):
        try:
            data = json.loads(Path(path).read_text(encoding="utf-8"))
            steps = clean_steps(data)
            check_steps(self.session, steps)
        except (OSError, ValueError) as error:
            QMessageBox.warning(self, APP_NAME,
                                tr("Não foi possível importar “{nome}”.").format(nome=Path(path).name)
                                + f"\n\n{error}")
            return -1
        name = data.get("name") if isinstance(data, dict) and isinstance(data.get("name"), str) else Path(path).stem
        index = self.store.add(name, steps)
        if index >= 0:
            self.list.setCurrentRow(index)
        return index

    def export_file(self):
        index = self.current()
        if index is None:
            return
        action = self.store.actions[index]
        path, _ = QFileDialog.getSaveFileName(self, tr("Exportar ação"), f"{action['name']}.json", tr("Ação (*.json)"))
        if path:
            self.export_path(index, path)

    def export_path(self, index, path):
        action = self.store.actions[index]
        Path(path).write_text(json.dumps({"name": action["name"], "steps": action["steps"]}, ensure_ascii=False,
                                         indent=2), encoding="utf-8")

    def open_batch(self):
        dialog = BatchDialog(self, self.window, self.store, self.current())
        self.window.batch_dialog = dialog  # testes
        try:
            dialog.exec()
        finally:
            self.window.batch_dialog = None

    def done(self, result):
        if self.recorder.active:
            self.recorder.stop()
        super().done(result)


def edit_steps_dialog(parent, session, name, steps):
    """Passos em JSON; OK só com tudo válido. Devolve a lista nova ou None."""
    d = QDialog(parent)
    d.setWindowTitle(tr("Passos de “{nome}”").format(nome=name))
    d.resize(560, 420)
    layout = QVBoxLayout(d)
    help_text = QLabel(tr("Um passo por objeto: {\"id\": comando, \"params\": {...}}. Os comandos são os de "
                       "openpixstudio-cli commands."))
    help_text.setObjectName("settingHelp")
    help_text.setWordWrap(True)
    layout.addWidget(help_text)
    editor = QPlainTextEdit(json.dumps(steps, ensure_ascii=False, indent=2))
    editor.setAccessibleName(tr("Passos em JSON"))
    layout.addWidget(editor, 1)
    error = QLabel()
    error.setObjectName("settingHelp")
    error.setWordWrap(True)
    layout.addWidget(error)
    row = QHBoxLayout()
    row.addStretch(1)
    cancel = QPushButton(tr("Cancelar"))
    cancel.clicked.connect(d.reject)
    ok = QPushButton(tr("OK"))
    ok.setObjectName("primary")
    row.addWidget(cancel)
    row.addWidget(ok)
    layout.addLayout(row)
    result = {}

    def accept():
        try:
            parsed = clean_steps(json.loads(editor.toPlainText() or "[]"))
            check_steps(session, parsed)
        except ValueError as problem:
            error.setText(tr("Não salvo: {motivo}").format(motivo=problem))
            return
        result["steps"] = parsed
        d.accept()

    ok.clicked.connect(accept)
    d.editor, d.error, d.ok_button = editor, error, ok  # testes
    parent.window.steps_editor = d
    try:
        d.exec()
    finally:
        parent.window.steps_editor = None
    return result.get("steps")


# ---------------------------------------------------------------------------
# Lote
# ---------------------------------------------------------------------------


class BatchDialog(QDialog):
    finished_run = Signal()

    def __init__(self, parent, window, store, index=None):
        super().__init__(parent)
        self.store = store
        self.window = window
        self.session = None
        self.queue = []
        self.done_count = self.failed = 0
        self.setWindowTitle(tr("Lote"))
        self.setMinimumWidth(520)
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        outer.setSpacing(0)
        body = QWidget()
        form = QGridLayout(body)
        form.setContentsMargins(18, 16, 18, 12)
        form.setHorizontalSpacing(10)
        form.setVerticalSpacing(10)
        form.setColumnStretch(1, 1)

        self.action = QComboBox()
        for action in store.actions:
            self.action.addItem(f"{action['name']} ({len(action['steps'])} passos)")
        if index is not None and 0 <= index < len(store.actions):
            self.action.setCurrentIndex(index)
        self.source = QLineEdit()
        self.target = QLineEdit()
        self.format = QComboBox()
        self.format.addItem(tr("Mesmo do original"), None)
        for key in OUTPUT_FORMATS:
            self.format.addItem(tr(FORMAT_LABELS[key]), key)
        self.suffix = QLineEdit()
        self.suffix.setPlaceholderText(tr("ex.: -web"))
        self.suffix.setMaxLength(40)
        rows = ((tr("Ação"), self.action, None), (tr("Pasta de entrada"), self.source, self.source),
                (tr("Pasta de saída"), self.target, self.target), (tr("Formato"), self.format, None),
                (tr("Sufixo do nome"), self.suffix, None))
        for row, (text, control, folder) in enumerate(rows):
            label = QLabel(text)
            label.setObjectName("fieldLabel")
            label.setBuddy(control)
            form.addWidget(label, row, 0)
            form.addWidget(control, row, 1)
            if folder is not None:
                form.addWidget(_button("Escolher…", lambda _=False, f=folder: self._pick(f)), row, 2)
        self.progress = QProgressBar()
        self.progress.setTextVisible(True)
        self.progress.hide()
        form.addWidget(self.progress, len(rows), 0, 1, 3)
        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        self.log.setAccessibleName(tr("Resultado do lote"))
        self.log.setMaximumBlockCount(5000)
        self.log.hide()
        form.addWidget(self.log, len(rows) + 1, 0, 1, 3)
        self.summary = QLabel(tr("Cada imagem abre, recebe a ação, é gravada na pasta de saída e fecha; os originais "
                              "não mudam."))
        self.summary.setObjectName("settingHelp")
        self.summary.setWordWrap(True)
        form.addWidget(self.summary, len(rows) + 2, 0, 1, 3)
        outer.addWidget(body, 1)
        footer = QWidget()
        footer.setObjectName("dialogFooter")
        buttons = QHBoxLayout(footer)
        buttons.setContentsMargins(16, 10, 16, 10)
        buttons.addStretch(1)
        self.close_button = _button(tr("Fechar"), self.reject)
        self.start_button = QPushButton(tr("Executar"))
        self.start_button.setObjectName("primary")
        self.start_button.clicked.connect(self.start)
        buttons.addWidget(self.close_button)
        buttons.addWidget(self.start_button)
        outer.addWidget(footer)
        self.start_button.setDefault(True)
        self.timer = QTimer(self)
        self.timer.setSingleShot(True)
        self.timer.setInterval(0)
        self.timer.timeout.connect(self._next)

    def _pick(self, field):
        folder = QFileDialog.getExistingDirectory(self, tr("Escolher pasta"), field.text())
        if folder:
            field.setText(folder)

    @property
    def running(self):
        return self.session is not None

    def start(self):
        """Confere o pedido e começa; devolve a mensagem de erro (vazia se começou)."""
        if self.running:
            self.stop()
            return ""
        problem = self._plan()
        if problem:
            self.summary.setText(problem)
            return problem
        self.session = AutomationSession()
        self.progress.setRange(0, len(self.queue))
        self.progress.setValue(0)
        self.progress.show()
        self.log.clear()
        self.log.show()
        self.start_button.setText(tr("Parar"))
        self.close_button.setEnabled(False)
        for widget in (self.action, self.source, self.target, self.format, self.suffix):
            widget.setEnabled(False)
        self.summary.setText(tr("Processando {n} imagens…").format(n=len(self.queue)))
        self.timer.start()
        return ""

    def _plan(self):
        index = self.action.currentIndex()
        if not 0 <= index < len(self.store.actions) or not self.store.actions[index]["steps"]:
            return tr("Escolha uma ação com passos.")
        source, target = self.source.text().strip(), self.target.text().strip()
        if not source or not Path(source).is_dir():
            return tr("Escolha uma pasta de entrada que exista.")
        if not target:
            return tr("Escolha a pasta de saída.")
        source, target = Path(source).resolve(), Path(target).resolve()
        if source == target:
            return tr("A pasta de saída é a de entrada: os originais seriam trocados. Escolha outra.")
        files = input_files(source)
        if not files:
            return tr("Nenhuma imagem na pasta de entrada.")
        try:
            target.mkdir(parents=True, exist_ok=True)
        except OSError as error:
            return tr("Não foi possível criar a pasta de saída: {erro}").format(
                erro=error.strerror or error)
        self.steps = list(self.store.actions[index]["steps"])
        fmt, suffix = self.format.currentData(), self.suffix.text().strip()
        if any(ch in suffix for ch in '\\/:*?"<>|'):
            return tr("O sufixo não pode ter \\ / : * ? \" < > |.")
        self.queue = [(path, output_path(path, target, fmt, suffix)) for path in files]
        self.total = len(self.queue)
        self.done_count = self.failed = 0
        return ""

    def _next(self):
        if not self.running:
            return
        if not self.queue:
            self._finish()
            return
        path, output = self.queue.pop(0)
        entry = process(self.session, path, self.steps, output)
        self.done_count += 1
        if entry["ok"]:
            self.log.appendPlainText(tr("Gravada: {origem} → {destino}").format(
                origem=path.name, destino=output.name))
        else:
            self.failed += 1
            self.log.appendPlainText(tr("Erro: {nome}: {erro}").format(nome=path.name, erro=entry["error"]))
        self.progress.setValue(self.done_count)
        self.timer.start()

    def stop(self):
        self.queue.clear()
        self._finish(stopped=True)

    def _finish(self, stopped=False):
        if self.session is not None:
            self.session.close()
            self.session = None
        saved = self.done_count - self.failed
        text = (tr("{feitas} de {total} imagens: {ok} gravada") if saved == 1
                else tr("{feitas} de {total} imagens: {ok} gravadas")).format(
            feitas=self.done_count, total=self.total, ok=saved)
        if self.failed:
            text += tr(", {n} com erro").format(n=self.failed)
        text += tr(" (interrompido).") if stopped else "."
        self.summary.setText(text)
        self.window.statusBar().showMessage(tr("Lote: {resumo}").format(resumo=text), 10000)
        self.start_button.setText(tr("Executar"))
        self.close_button.setEnabled(True)
        for widget in (self.action, self.source, self.target, self.format, self.suffix):
            widget.setEnabled(True)
        self.finished_run.emit()

    def run_all(self):
        """Testes e automação: começa e processa tudo sem esperar o laço de eventos."""
        problem = self.start()
        if problem:
            return problem
        self.timer.stop()
        while self.running:
            self._next()
        return ""

    def reject(self):
        if self.running:
            self.stop()
        super().reject()


def install(window):
    store = ActionStore(library_dir() if window.restore else None, window)
    recorder = Recorder(window, store)
    window.action_store = store
    window.recorder = recorder
    window.actions_dialog = None

    def show_actions():
        if window.actions_dialog is None:
            window.actions_dialog = ActionsDialog(window, store, recorder)
        window.actions_dialog.show()
        window.actions_dialog.raise_()
        window.actions_dialog.activateWindow()
        return window.actions_dialog

    def show_batch():
        dialog = BatchDialog(window, window, store, 0 if store.actions else None)
        window.batch_dialog = dialog
        try:
            dialog.exec()
        finally:
            window.batch_dialog = None

    window.show_actions = show_actions
    window.batch_dialog = None
    window.add_action("Arquivo/Automatizar", "file.actions", "Ações…", show_actions, shortcut="Alt+F9",
                      separator=True)
    window.add_action("Arquivo/Automatizar", "file.batch", "Lote…", show_batch)
