"""Cliente da janela aberta: `openpixstudio-cli --bridge` (especificacao/20).

A janela do OpenPix Studio, com o controle ligado (Preferências › Automação ou `--control`),
escuta só em 127.0.0.1 numa porta escolhida pelo sistema e grava porta, senha e
processo em paths.control_file(). Este cliente lê esse arquivo, conecta, apresenta a
senha e as pastas liberadas e depois fala o mesmo protocolo do `serve` (um JSON por
linha). RemoteSession tem a mesma cara de AutomationSession para os transportes
(serve, mcp) e para `run`, então o agente mexe no documento que o usuário está vendo.
"""

import base64
import json
import socket

from ui.automation.schema import CommandError
from ui.paths import control_file

CONNECT_TIMEOUT = 5.0
REPLY_TIMEOUT = 600.0  # filtros grandes podem levar um tempo
MAX_REPLY = 64 << 20  # a prévia em PNG cabe com folga


class BridgeError(RuntimeError):
    """Sem janela para conversar (arquivo ausente, porta fechada, senha recusada)."""


def read_control(path=None):
    path = path or control_file()
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        raise BridgeError("nenhuma janela do OpenPix Studio aceita controle agora: abra o OpenPix Studio e ligue "
                          "Editar › Preferências › Automação (ou inicie com --control)") from None
    except (OSError, ValueError) as error:
        raise BridgeError(f"arquivo de controle ilegível ({path}): {error}") from None
    port, token = data.get("port") if isinstance(data, dict) else None, data.get("token") if isinstance(data, dict) else None
    if not isinstance(port, int) or not 0 < port < 65536 or not isinstance(token, str) or not token:
        raise BridgeError(f"arquivo de controle inválido: {path}")
    return data


class RemoteSession:
    """Fala com a janela aberta. Use `with` ou close()."""

    live = True

    def __init__(self, *, read_roots=None, write_root=None, path=None):
        control = read_control(path)
        try:
            self._socket = socket.create_connection(("127.0.0.1", control["port"]), timeout=CONNECT_TIMEOUT)
        except OSError as error:
            raise BridgeError(f"a janela do OpenPix Studio não respondeu na porta {control['port']} ({error}); "
                              "ela foi fechada?") from None
        self._socket.settimeout(REPLY_TIMEOUT)
        self._stream = self._socket.makefile("rwb")
        self._next = 0
        hello = {"token": control["token"], "client": "openpixstudio-cli"}
        if read_roots is not None:
            hello["read_roots"] = list(read_roots)
        if write_root is not None:
            hello["write_root"] = write_root
        try:
            self.window = self._call("hello", hello)
        except CommandError as error:
            self.close()
            raise BridgeError(f"a janela recusou a conexão: {error}") from None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        stream, self._stream = getattr(self, "_stream", None), None
        if stream is not None:
            try:
                stream.write(b'{"method":"quit"}\n')
                stream.flush()
            except OSError:
                pass
            stream.close()
        sock = getattr(self, "_socket", None)
        if sock is not None:
            sock.close()
            self._socket = None

    def _call(self, method, params=None):
        if self._stream is None:
            raise BridgeError("conexão com a janela já fechada")
        self._next += 1
        line = json.dumps({"id": self._next, "method": method, "params": params or {}}, ensure_ascii=False)
        try:
            self._stream.write(line.encode("utf-8") + b"\n")
            self._stream.flush()
            raw = self._stream.readline(MAX_REPLY + 1)
        except OSError as error:
            raise BridgeError(f"a conexão com a janela caiu: {error}") from None
        if not raw:
            raise BridgeError("a janela do OpenPix Studio fechou a conexão")
        if len(raw) > MAX_REPLY:
            raise BridgeError("resposta da janela grande demais")
        try:
            reply = json.loads(raw.decode("utf-8"))
        except (ValueError, UnicodeDecodeError) as error:
            raise BridgeError(f"resposta inválida da janela: {error}") from None
        if not isinstance(reply, dict) or reply.get("id") != self._next:
            raise BridgeError("resposta fora de ordem da janela")
        if not reply.get("ok"):
            raise CommandError(str(reply.get("error") or "recusado pela janela"))
        return reply.get("result")

    # mesma interface que os transportes usam em AutomationSession
    def info(self):
        return self._call("info")

    def commands(self, text=None, enabled_only=False, group=None):
        params = {"enabled_only": enabled_only}
        if text:
            params["text"] = text
        if group:
            params["group"] = group
        return self._call("commands", params)

    def describe(self, command_id):
        return self._call("describe", {"id": command_id})

    def run(self, command_id, params=None):
        return self._call("run", {"id": command_id, "params": params or {}})

    def batch(self, steps, stop_on_error=True):
        return self._call("batch", {"steps": steps, "stop_on_error": stop_on_error})

    def inspect(self):
        return self._call("inspect")

    def preview_png(self, max_side=1024):
        result = self._call("preview", {"max_side": max_side})
        return base64.b64decode(result["png_base64"]), result["width"], result["height"]
