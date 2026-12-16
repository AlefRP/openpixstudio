"""Transportes da automação: JSON por linha (`serve`) e MCP por stdio (`mcp`).

Os dois falam com uma AutomationSession e nunca escrevem nada além das respostas
na saída: avisos vão para stderr, para não corromper o protocolo. Cada linha de
pedido tem um teto de tamanho, o lote tem um teto de passos e a prévia um teto de
lado; o que passar disso é recusado com erro, sem tocar no motor.

O MCP segue a especificação pública (JSON-RPC 2.0, uma mensagem por linha):
initialize, ping, tools/list e tools/call. As ferramentas são genéricas (listar,
descrever e executar comandos, lote, inspecionar e prévia) em vez de uma por
comando, para que o catálogo inteiro não pese no contexto do agente.
"""

import base64
import json
import sys

from ui import crashlog
from ui.automation.schema import CommandError
from ui.brand import APP_NAME, APP_VERSION

MAX_LINE = 1 << 20  # 1 MiB por pedido
MAX_BATCH = 256
MAX_PREVIEW = 2048
MCP_VERSIONS = ("2025-06-18", "2025-03-26", "2024-11-05")

INSTRUCTIONS = (
    f"{APP_NAME} é um editor de imagens. Coordenadas são pixels do documento (0,0 no canto superior "
    "esquerdo). Fluxo típico: list_commands para achar o id, describe_command para ver os parâmetros, "
    "run_command para executar (ou run_batch para vários passos), inspect_document para ver camadas e "
    "histórico e preview_document para ver o resultado. Cada comando que muda o documento vira um "
    "estado no histórico (history.undo desfaz). Arquivos só podem ser lidos e gravados nas pastas "
    "concedidas ao iniciar o servidor. Para preencher uma área com uma imagem gerada: doc.export + "
    "select.save_mask, gerar fora, depois layer.place e layer.mask {operation: add, mode: from_selection}."
)


def _json(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"))


def _preview(session, max_side):
    if not isinstance(max_side, int) or isinstance(max_side, bool) or not 16 <= max_side <= MAX_PREVIEW:
        raise CommandError(f"`max_side` precisa ser inteiro de 16 a {MAX_PREVIEW}")
    data, width, height = session.preview_png(max_side)
    return data, width, height


def _steps(params):
    steps = params.get("steps")
    if not isinstance(steps, list):
        raise CommandError("`steps` precisa ser uma lista de {\"id\": ..., \"params\": {...}}")
    if len(steps) > MAX_BATCH:
        raise CommandError(f"lote longo demais ({len(steps)} passos; máximo {MAX_BATCH})")
    stop = params.get("stop_on_error", True)
    if not isinstance(stop, bool):
        raise CommandError("`stop_on_error` precisa ser true ou false")
    return steps, stop


def _text_param(params, name):
    value = params.get(name)
    if value is not None and not isinstance(value, str):
        raise CommandError(f"`{name}` precisa ser texto")
    return value


def _describe(session, command_id):
    if not isinstance(command_id, str):
        raise CommandError("`id` precisa ser o id de um comando")
    return session.describe(command_id)


def _commands(session, params):
    enabled = params.get("enabled_only", False)
    if not isinstance(enabled, bool):
        raise CommandError("`enabled_only` precisa ser true ou false")
    rows = session.commands(_text_param(params, "text"), enabled, _text_param(params, "group"))
    return [{"id": r["id"], "label": r["label"], "group": r["group"], "enabled": r["enabled"]} for r in rows]


# ---------------------------------------------------------------------------
# serve: {"id": ..., "method": ..., "params": {...}} → {"id": ..., "ok": ..., "result"|"error": ...}
# ---------------------------------------------------------------------------

SERVE_METHODS = ("info", "commands", "describe", "run", "batch", "inspect", "preview", "quit")


def _serve_one(session, method, params):
    if method == "info":
        return session.info()
    if method == "commands":
        return _commands(session, params)
    if method == "describe":
        return _describe(session, params.get("id"))
    if method == "run":
        if not isinstance(params.get("id"), str):
            raise CommandError("`run` precisa de `id` (comando) e, opcionalmente, `params`")
        return session.run(params["id"], params.get("params"))
    if method == "batch":
        steps, stop = _steps(params)
        return session.batch(steps, stop)
    if method == "inspect":
        return session.inspect()
    if method == "preview":
        data, width, height = _preview(session, params.get("max_side", 1024))
        return {"width": width, "height": height, "png_base64": base64.b64encode(data).decode("ascii")}
    raise CommandError(f"método desconhecido `{method}`; use {', '.join(SERVE_METHODS)}")


def parse_request(raw):
    """Linha de pedido → (id, método, params); CommandError se a forma estiver errada."""
    try:
        request = json.loads(raw.decode("utf-8"))
    except (ValueError, UnicodeDecodeError) as error:
        raise CommandError(f"JSON inválido: {error}") from None
    if not isinstance(request, dict) or not isinstance(request.get("method"), str):
        raise CommandError("pedido precisa ser {\"id\": ..., \"method\": ..., \"params\": {...}}")
    params = request.get("params") or {}
    if not isinstance(params, dict):
        raise CommandError("`params` precisa ser um objeto")
    return request.get("id"), request["method"], params


def respond(session, raw):
    """Uma linha de pedido do `serve` → (resposta, fim?). Também usado pela janela aberta
    (ui/features/control.py), que fala o mesmo protocolo com `openpixstudio-cli --bridge`."""
    request_id = None
    try:
        request_id, method, params = parse_request(raw)
        if method == "quit":
            return {"id": request_id, "ok": True, "result": None}, True
        return {"id": request_id, "ok": True, "result": _serve_one(session, method, params)}, False
    except CommandError as error:
        return {"id": request_id, "ok": False, "error": str(error)}, False
    except (OSError, RuntimeError, ValueError) as error:  # o servidor continua de pé
        return {"id": request_id, "ok": False, "error": f"erro interno: {error}"}, False
    except Exception:  # noqa: BLE001 — defeito do programa: registra e o servidor continua de pé
        return {"id": request_id, "ok": False, "error": internal_error("serve")}, False


def internal_error(where):
    """Registra a exceção em andamento (ui/crashlog.py) e devolve a mensagem para o cliente:
    o agente sabe que a culpa não é do pedido e onde está o detalhe."""
    exc_type, exc, tb = sys.exc_info()
    path = crashlog.record(exc_type, exc, tb, where)
    where_logged = f"; detalhes em {path}" if path else ""
    return f"erro interno do OpenPix Studio ({exc_type.__name__}: {exc}){where_logged}"


def serve(session, source, sink):
    """Lê pedidos de `source` (bytes por linha) e escreve respostas em `sink` (bytes)."""

    def reply(message):
        sink.write(_json(message).encode("utf-8") + b"\n")
        sink.flush()

    for raw in _lines(source):
        if raw is None:
            reply({"id": None, "ok": False, "error": f"pedido maior que {MAX_LINE} bytes"})
            continue
        if not raw.strip():
            continue
        message, done = respond(session, raw)
        reply(message)
        if done:
            return


def _lines(source):
    """Linhas de bytes; None no lugar de uma linha longa demais (o resto dela é descartado)."""
    while True:
        line = source.readline(MAX_LINE + 1)
        if not line:
            return
        if len(line) > MAX_LINE and not line.endswith(b"\n"):
            while True:  # descarta até o fim da linha
                rest = source.readline(MAX_LINE)
                if not rest or rest.endswith(b"\n"):
                    break
            yield None
            continue
        yield line


# ---------------------------------------------------------------------------
# MCP (JSON-RPC 2.0 por stdio)
# ---------------------------------------------------------------------------

PARSE_ERROR, INVALID_REQUEST, METHOD_NOT_FOUND, INVALID_PARAMS = -32700, -32600, -32601, -32602
INTERNAL_ERROR = -32603


def _tool(name, description, properties=None, required=()):
    return {"name": name, "description": description,
            "inputSchema": {"type": "object", "properties": properties or {}, "required": list(required),
                            "additionalProperties": False}}


TOOLS = (
    _tool("list_commands", "Lista os comandos do editor (id, rótulo, grupo e se está habilitado agora).",
          {"text": {"type": "string", "description": "filtra por trecho do id, rótulo ou descrição"},
           "group": {"type": "string", "description": "documento, editar, seleção, camada, ferramenta, ajuste, filtro…"},
           "enabled_only": {"type": "boolean", "description": "só os que podem rodar agora"}}),
    _tool("describe_command", "Parâmetros, faixas e esquema JSON de um comando.",
          {"id": {"type": "string"}}, ("id",)),
    _tool("run_command", "Executa um comando. Devolve o resultado, se o documento mudou e a mensagem de estado.",
          {"id": {"type": "string"}, "params": {"type": "object", "description": "parâmetros (veja describe_command)"}},
          ("id",)),
    _tool("run_batch", f"Executa até {MAX_BATCH} comandos em ordem. Não é transação: o que já rodou fica.",
          {"steps": {"type": "array", "items": {"type": "object", "properties": {
              "id": {"type": "string"}, "params": {"type": "object"}}, "required": ["id"]}},
           "stop_on_error": {"type": "boolean", "default": True}}, ("steps",)),
    _tool("inspect_document", "Documentos abertos, cores, ferramenta e, do documento ativo, tamanho, camadas, "
          "seleção, guias, canais e histórico."),
    _tool("preview_document", "Imagem PNG da composição do documento ativo.",
          {"max_side": {"type": "integer", "minimum": 16, "maximum": MAX_PREVIEW, "default": 1024}}),
)


class _RpcError(Exception):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


def _call_tool(session, name, arguments):
    """Resultado de tools/call: erro de comando volta como isError (o agente lê e corrige)."""
    try:
        if name == "list_commands":
            value = _commands(session, arguments)
        elif name == "describe_command":
            value = _describe(session, arguments.get("id"))
        elif name == "run_command":
            if not isinstance(arguments.get("id"), str):
                raise CommandError("`id` precisa ser o id de um comando")
            value = session.run(arguments["id"], arguments.get("params"))
        elif name == "run_batch":
            steps, stop = _steps(arguments)
            value = session.batch(steps, stop)
            return {"content": [{"type": "text", "text": _json(value)}], "isError": not value["ok"]}
        elif name == "inspect_document":
            value = session.inspect()
        elif name == "preview_document":
            data, width, height = _preview(session, arguments.get("max_side", 1024))
            return {"content": [{"type": "image", "data": base64.b64encode(data).decode("ascii"),
                                 "mimeType": "image/png"},
                                {"type": "text", "text": f"{width} × {height} px"}], "isError": False}
        else:
            raise _RpcError(INVALID_PARAMS, f"ferramenta desconhecida: {name}")
    except CommandError as error:
        return {"content": [{"type": "text", "text": str(error)}], "isError": True}
    except (ValueError, OSError, RuntimeError) as error:  # o servidor continua de pé
        return {"content": [{"type": "text", "text": f"erro interno: {error}"}], "isError": True}
    except _RpcError:
        raise
    except Exception:  # noqa: BLE001 — defeito do programa: registra e o servidor continua de pé
        return {"content": [{"type": "text", "text": internal_error("mcp")}], "isError": True}
    return {"content": [{"type": "text", "text": _json(value)}], "isError": False}


def _mcp_result(session, method, params):
    if method == "initialize":
        asked = params.get("protocolVersion")
        version = asked if asked in MCP_VERSIONS else MCP_VERSIONS[0]
        return {"protocolVersion": version, "capabilities": {"tools": {"listChanged": False}},
                "serverInfo": {"name": "openpixstudio", "title": APP_NAME, "version": APP_VERSION},
                "instructions": INSTRUCTIONS}
    if method == "ping":
        return {}
    if method == "tools/list":
        return {"tools": list(TOOLS)}
    if method == "tools/call":
        name, arguments = params.get("name"), params.get("arguments") or {}
        if not isinstance(name, str) or not isinstance(arguments, dict):
            raise _RpcError(INVALID_PARAMS, "tools/call precisa de `name` e `arguments` (objeto)")
        return _call_tool(session, name, arguments)
    raise _RpcError(METHOD_NOT_FOUND, f"método não suportado: {method}")


def mcp(session, source, sink):
    """Servidor MCP: mensagens JSON-RPC por linha em `source`/`sink` (bytes)."""

    def send(message):
        sink.write(_json({"jsonrpc": "2.0", **message}).encode("utf-8") + b"\n")
        sink.flush()

    for raw in _lines(source):
        if raw is None:
            send({"id": None, "error": {"code": INVALID_REQUEST, "message": f"mensagem maior que {MAX_LINE} bytes"}})
            continue
        if not raw.strip():
            continue
        try:
            message = json.loads(raw.decode("utf-8"))
        except (ValueError, UnicodeDecodeError) as error:
            send({"id": None, "error": {"code": PARSE_ERROR, "message": f"JSON inválido: {error}"}})
            continue
        if not isinstance(message, dict) or not isinstance(message.get("method"), str):
            if isinstance(message, dict) and ("result" in message or "error" in message):
                continue  # resposta do cliente a algo que não pedimos
            send({"id": None, "error": {"code": INVALID_REQUEST, "message": "mensagem JSON-RPC inválida"}})
            continue
        if "id" not in message:  # notificação (ex.: notifications/initialized): sem resposta
            continue
        params = message.get("params") or {}
        try:
            if not isinstance(params, dict):
                raise _RpcError(INVALID_PARAMS, "`params` precisa ser um objeto")
            send({"id": message["id"], "result": _mcp_result(session, message["method"], params)})
        except _RpcError as error:
            send({"id": message["id"], "error": {"code": error.code, "message": str(error)}})
        except Exception:  # noqa: BLE001 — defeito fora de tools/call: erro JSON-RPC, servidor de pé
            send({"id": message["id"], "error": {"code": INTERNAL_ERROR, "message": internal_error("mcp")}})
