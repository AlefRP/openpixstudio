"""Controle da janela aberta pela linha de comando e por agentes de IA (especificacao/20).

Desligado por padrão. Ligado (Editar › Preferências › Automação, ou `--control` ao
iniciar), a janela escuta só em 127.0.0.1, numa porta escolhida pelo sistema, e grava
porta, senha aleatória e processo em paths.control_file() — um arquivo na pasta do
usuário. `openpixstudio-cli --bridge` lê esse arquivo, apresenta a senha e as pastas que
liberou e fala o protocolo do `serve` (ui/automation/protocol.py), um JSON por linha.

Cada pedido roda na thread da interface, sobre o motor da própria janela, por uma
AutomationSession em modo `live`: a vista e o encaixe do usuário ficam como estão, e
a janela recusa pedidos enquanto há um diálogo aberto, um botão do mouse apertado ou
uma transformação na tela. Depois de cada pedido a janela se atualiza.
"""

import hmac
import json
import os
from pathlib import Path
import secrets

from PySide6.QtCore import QObject, Qt
from PySide6.QtNetwork import QHostAddress, QTcpServer
from PySide6.QtWidgets import QApplication

from ui.automation.protocol import MAX_LINE, internal_error, parse_request, respond
from ui.automation.schema import CommandError
from ui.automation.session import AutomationSession
from ui.brand import APP_NAME, APP_VERSION
from ui.paths import control_file
from ui.translations import tr

SETTINGS_KEY = "control/enabled"
MAX_CLIENTS = 4
MAX_FAILED = 8  # senhas erradas seguidas antes de desligar o controle
MUTATING = {"run", "batch"}


def _write_private(path, text):
    """Grava só para o usuário (0600 onde o sistema respeita; no Windows a pasta já é dele)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    descriptor = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(descriptor, "w", encoding="utf-8") as stream:
        stream.write(text)
    os.replace(temporary, path)


class _Client:
    def __init__(self, socket):
        self.socket = socket
        self.buffer = b""
        self.session = None


class ControlServer(QObject):
    def __init__(self, window, path=None):
        super().__init__(window)
        self.window = window
        self.path = Path(path) if path else control_file()
        self.server = None
        self.token = None
        self.clients = {}
        self.failed = 0
        self._busy = False

    @property
    def enabled(self):
        return self.server is not None and self.server.isListening()

    @property
    def port(self):
        return self.server.serverPort() if self.enabled else 0

    def set_enabled(self, on):
        if on and not self.enabled:
            return self.start()
        if not on and self.enabled:
            self.stop()
        return self.enabled == bool(on)

    def start(self):
        server = QTcpServer(self)
        server.setMaxPendingConnections(MAX_CLIENTS)
        if not server.listen(QHostAddress(QHostAddress.SpecialAddress.LocalHost), 0):
            self.window.statusBar().showMessage(tr("Controle pela linha de comando: {erro}").format(erro=server.errorString()), 6000)
            server.deleteLater()
            return False
        self.server, self.token, self.failed = server, secrets.token_urlsafe(32), 0
        server.newConnection.connect(self._accept)
        try:
            _write_private(self.path, json.dumps({
                "app": APP_NAME, "version": APP_VERSION, "pid": os.getpid(),
                "port": server.serverPort(), "token": self.token}))
        except OSError as error:
            self.stop()
            self.window.statusBar().showMessage(tr("Controle pela linha de comando: {erro}").format(erro=error), 6000)
            return False
        return True

    def stop(self):
        for client in list(self.clients.values()):
            client.socket.abort()
        self.clients.clear()
        if self.server is not None:
            self.server.close()
            self.server.deleteLater()
            self.server = None
        try:  # só apaga o arquivo se ainda for desta janela (outra pode ter assumido)
            if self.token and json.loads(self.path.read_text(encoding="utf-8")).get("token") == self.token:
                self.path.unlink()
        except (OSError, ValueError, AttributeError):
            pass
        self.token = None

    # ---- conexões ----

    def _accept(self):
        while self.server is not None and self.server.hasPendingConnections():
            socket = self.server.nextPendingConnection()
            if len(self.clients) >= MAX_CLIENTS:
                self._send(socket, {"id": None, "ok": False, "error": tr("conexões demais com a janela")})
                socket.disconnectFromHost()
                continue
            client = _Client(socket)
            self.clients[socket] = client
            socket.readyRead.connect(lambda s=socket: self._read(s))
            socket.disconnected.connect(lambda s=socket: self._drop(s))

    def _drop(self, socket):
        client = self.clients.pop(socket, None)
        if client is not None and client.session is not None:
            client.session.engine = None  # o motor é da janela; a sessão não o fecha
        socket.deleteLater()

    @staticmethod
    def _send(socket, message):
        socket.write(json.dumps(message, ensure_ascii=False, separators=(",", ":")).encode("utf-8") + b"\n")
        socket.flush()

    def _read(self, socket):
        client = self.clients.get(socket)
        if client is None:
            return
        client.buffer += bytes(socket.readAll())
        while b"\n" in client.buffer and socket in self.clients:
            line, client.buffer = client.buffer.split(b"\n", 1)
            if not line.strip():
                continue
            try:
                self._handle(client, line)
            except Exception:  # noqa: BLE001 — defeito da janela: registra, responde e o controle segue
                self._busy = False
                message = internal_error("controle")
                try:
                    request_id = parse_request(line)[0]  # o cliente confere a ordem pelo id
                except Exception:  # noqa: BLE001
                    request_id = None
                if socket in self.clients:
                    self._send(socket, {"id": request_id, "ok": False, "error": message})
        if socket in self.clients and len(client.buffer) > MAX_LINE:
            self._send(socket, {"id": None, "ok": False, "error": f"pedido maior que {MAX_LINE} bytes"})
            socket.disconnectFromHost()

    def _handle(self, client, line):
        socket = client.socket
        if client.session is None:
            self._hello(client, line)
            return
        try:
            request_id, method, _ = parse_request(line)
        except CommandError as error:
            self._send(socket, {"id": None, "ok": False, "error": str(error)})
            return
        if method == "quit":
            socket.disconnectFromHost()
            return
        busy = self._busy_reason() if method in MUTATING else None
        if busy:
            self._send(socket, {"id": request_id, "ok": False, "error": busy})
            return
        self._busy = True
        try:
            reply, _ = respond(client.session, line)
        finally:
            self._busy = False
        self._send(socket, reply)
        if method in MUTATING:
            self.window.refresh()

    def _hello(self, client, line):
        socket = client.socket
        try:
            request_id, method, params = parse_request(line)
        except CommandError:
            request_id, method, params = None, "", {}
        token = params.get("token")
        if method != "hello" or not isinstance(token, str) or not hmac.compare_digest(
                token.encode("utf-8"), self.token.encode("utf-8")):
            self.failed += 1
            self._send(socket, {"id": request_id, "ok": False, "error": tr("senha de controle inválida")})
            socket.disconnectFromHost()
            if self.failed >= MAX_FAILED:  # alguém tentando adivinhar: desliga
                self.stop()
                self.window.statusBar().showMessage(
                    tr("Controle pela linha de comando desligado depois de senhas erradas repetidas."), 8000)
            return
        try:
            read, write = params.get("read_roots"), params.get("write_root")
            if read is not None and (not isinstance(read, list) or not all(isinstance(p, str) for p in read)):
                raise CommandError("`read_roots` precisa ser uma lista de pastas")
            if write is not None and not isinstance(write, str):
                raise CommandError("`write_root` precisa ser uma pasta")
            for folder in (read or []) + ([write] if write else []):
                if not Path(folder).is_dir():
                    raise CommandError(f"pasta não encontrada: {folder}")
            client.session = AutomationSession(self.window.engine, read_roots=read, write_root=write, live=True)
        except CommandError as error:
            self._send(socket, {"id": request_id, "ok": False, "error": str(error)})
            socket.disconnectFromHost()
            return
        self.failed = 0
        info = client.session.info()
        self._send(socket, {"id": request_id, "ok": True, "result": info})

    def _busy_reason(self):
        window = self.window
        if self._busy:
            return tr("a janela ainda está atendendo outro pedido")
        if QApplication.activeModalWidget() is not None:
            return "a janela está com um diálogo aberto; feche-o e tente de novo"
        if QApplication.mouseButtons() != Qt.MouseButton.NoButton:
            return tr("o usuário está usando o mouse no documento agora")
        transform = getattr(window.canvas, "transform", None)
        if transform is not None and getattr(transform, "active", False):
            return "há uma transformação em andamento na janela; confirme ou cancele antes"
        return None


def install(window):
    control = ControlServer(window)
    window.control = control
    if window.restore and window.settings.value(SETTINGS_KEY, False, type=bool):
        control.set_enabled(True)
    app = QApplication.instance()
    if app is not None:
        app.aboutToQuit.connect(control.stop)
