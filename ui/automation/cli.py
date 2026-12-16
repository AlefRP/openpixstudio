"""Linha de comando do OpenPix Studio (openpixstudio-cli): o motor sem janela.

    openpixstudio-cli commands [TEXTO] [--group G] [--enabled] [--json]
    openpixstudio-cli describe ID [--json]
    openpixstudio-cli info ARQUIVO
    openpixstudio-cli convert ENTRADA SAÍDA [--quality N] [--width W] [--height H] [--resample R] [--opaque]
    openpixstudio-cli run [ARQUIVO | --new LxA[:fundo]] [--cmd ID [chave=valor ...]]... [--script passos.json]
                     [--out IMAGEM] [--save PROJETO.opx] [--keep-going]
    openpixstudio-cli batch --script passos.json --in PASTA --out PASTA [--format png] [--suffix S] [--in-place]
    openpixstudio-cli serve [--read-root PASTA]... [--write-root PASTA]
    openpixstudio-cli mcp   [--read-root PASTA]... [--write-root PASTA]

Saída em JSON (UTF-8) para quem automatiza; erros em stderr. Código de saída: 0 deu
certo, 1 algum comando falhou, 2 uso incorreto. `run`, `convert`, `info` e `batch`
são de uso local e confiável: aceitam qualquer caminho do usuário. `serve` e `mcp`
recebem pedidos de outro programa (um agente de IA) e só leem/gravam nas pastas
dadas ao iniciar; sem pasta, nenhum arquivo é tocado.
"""

import argparse
import json
from pathlib import Path
import sys

from ui.automation.schema import CommandError, parse_cli_value
from ui.brand import APP_NAME, APP_VERSION

EXPORT_FORMATS = ("png", "jpg", "tif", "bmp", "tga", "psd", "pcx", "wbmp", "pbm", "pgm", "ppm", "pnm", "pam",
                  "pfm", "hdr", "pic", "pxr", "cin", "dpx", "apx")
CONVERT_SUFFIXES = {".png", ".jpg", ".jpeg", ".tif", ".tiff", ".bmp", ".tga", ".psd", ".pcx", ".wbmp", ".pbm",
                    ".pgm", ".ppm", ".pnm", ".pam", ".pfm", ".hdr", ".pic", ".pxr", ".cin", ".dpx", ".opx"}
from ui.automation.batch import INPUT_SUFFIXES, WRITABLE, input_files, output_path, process, save_step  # noqa: F401
BACKGROUNDS = ("white", "black", "transparent", "foreground", "background")


class UsageError(Exception):
    """Pedido mal formado na linha de comando (código de saída 2)."""


def _print_json(value):
    print(json.dumps(value, ensure_ascii=False, indent=2))


def _session(bridge=False, **kwargs):
    """Motor próprio, ou a janela aberta do OpenPix Studio com --bridge (ui/automation/bridge.py)."""
    if bridge:
        from ui.automation.bridge import RemoteSession

        return RemoteSession(**kwargs)
    from ui.automation.session import AutomationSession  # carrega o motor só quando precisa

    return AutomationSession(**kwargs)


# ---------------------------------------------------------------------------
# Passos
# ---------------------------------------------------------------------------

def parse_step(tokens):
    """['effect.gaussian_blur', 'radius=4'] → {"id": ..., "params": {...}}.

    Depois do id vem um objeto JSON inteiro ('{"radius": 4}') ou pares chave=valor, em
    que o valor é JSON quando der (números, true, listas) e texto caso contrário.
    """
    command_id, rest = tokens[0], tokens[1:]
    if rest and rest[0].lstrip().startswith("{"):
        if len(rest) > 1:
            raise UsageError(f"`{command_id}`: depois do objeto JSON não cabem outros parâmetros")
        try:
            params = json.loads(rest[0])
        except ValueError as error:
            raise UsageError(f"`{command_id}`: parâmetros JSON inválidos ({error})") from None
        if not isinstance(params, dict):
            raise UsageError(f"`{command_id}`: os parâmetros precisam ser um objeto JSON")
        return {"id": command_id, "params": params}
    params = {}
    for item in rest:
        key, sep, value = item.partition("=")
        if not sep or not key:
            raise UsageError(f"`{command_id}`: parâmetro `{item}` precisa ser chave=valor")
        if key in params:
            raise UsageError(f"`{command_id}`: parâmetro `{key}` repetido")
        params[key] = parse_cli_value(value)
    return {"id": command_id, "params": params}


def load_script(path):
    """Passos de um arquivo JSON: uma lista [{id, params}] ou {"steps": [...]}."""
    try:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
    except OSError as error:
        raise UsageError(f"não foi possível ler {path}: {error.strerror or error}") from None
    except ValueError as error:
        raise UsageError(f"{path}: JSON inválido ({error})") from None
    steps = data.get("steps") if isinstance(data, dict) else data
    if not isinstance(steps, list) or not all(isinstance(s, dict) and isinstance(s.get("id"), str) for s in steps):
        raise UsageError(f"{path}: use uma lista de passos {{\"id\": ..., \"params\": {{...}}}} ou {{\"steps\": [...]}}")
    return steps


def parse_new(text):
    """'800x600' ou '800x600:transparent' → parâmetros de doc.new."""
    size, _, background = text.partition(":")
    try:
        width, height = (int(n) for n in size.lower().split("x"))
    except ValueError:
        raise UsageError(f"--new {text!r}: use LARGURAxALTURA, ex.: 800x600 ou 800x600:transparent") from None
    params = {"width": width, "height": height}
    if background:
        if background not in BACKGROUNDS:
            raise UsageError(f"--new: fundo {background!r}; use {', '.join(BACKGROUNDS)}")
        params["background"] = background
    return params


_save_step = save_step


# ---------------------------------------------------------------------------
# Subcomandos
# ---------------------------------------------------------------------------

def cmd_commands(args):
    with _session() as session:
        rows = session.commands(args.text, False, args.group)
    if args.json:
        _print_json(rows)
        return 0
    width = max((len(r["id"]) for r in rows), default=0)
    group = None
    for row in sorted(rows, key=lambda r: (r["group"], r["id"])):
        if row["group"] != group:
            group = row["group"]
            print(f"\n[{group}]")
        print(f"  {row['id']:<{width}}  {row['label']}")
    print(f"\n{len(rows)} comando(s). Detalhes: openpixstudio-cli describe ID")
    return 0


def cmd_describe(args):
    with _session() as session:
        try:
            command = session.command(args.id)
        except CommandError as error:
            raise UsageError(str(error)) from None
        row = command.describe(session.state())
        row["input_schema"] = command.input_schema()
    if args.json:
        _print_json(row)
        return 0
    print(f"{row['id']} — {row['label']} [{row['group']}]")
    if row["description"]:
        print(f"  {row['description']}")
    if not row["params"]:
        print("  (sem parâmetros)")
    for p in row["params"]:
        extra = []
        if p.get("choices"):
            extra.append("um de: " + ", ".join(map(str, p["choices"])))
        if "minimum" in p or "maximum" in p:
            extra.append(f"faixa {p.get('minimum', '…')}..{p.get('maximum', '…')}")
        if "default" in p:
            extra.append(f"padrão {p['default']}")
        need = "obrigatório" if p["required"] else "opcional"
        print(f"  {p['name']} ({p['type']}, {need}) {p['description']}" + (f" — {'; '.join(extra)}" if extra else ""))
    return 0


def _fail(result):
    for entry in result["results"]:
        if not entry["ok"]:
            where = f"passo {entry['step']}" + (f" ({entry['id']})" if entry.get("id") else "")
            print(f"openpixstudio-cli: {where}: {entry['error']}", file=sys.stderr)
    return 1


def cmd_run(args):
    steps = []
    if args.file and args.new:
        raise UsageError("use ARQUIVO ou --new, não os dois")
    if args.file:
        steps.append({"id": "doc.open", "params": {"path": args.file}})
    elif args.new:
        steps.append({"id": "doc.new", "params": parse_new(args.new)})
    if args.script:
        steps.extend(load_script(args.script))
    steps.extend(parse_step(tokens) for tokens in args.cmd or ())
    if args.save:
        if Path(args.save).suffix.lower() != ".opx":
            raise UsageError("--save grava o projeto: use um caminho .opx (para imagem, --out)")
        steps.append(_save_step(args.save))
    if args.out:
        steps.append(_save_step(args.out))
    if not steps:
        raise UsageError("nada a fazer: informe ARQUIVO, --new, --cmd ou --script")
    with _session(args.bridge) as session:
        result = session.batch(steps, stop_on_error=not args.keep_going)
        result["document"] = session.inspect()["document"] if not args.quiet else None
    if not args.quiet:
        _print_json(result)
    return 0 if result["ok"] else _fail(result)


def cmd_convert(args):
    source, target = Path(args.input), Path(args.output)
    if target.suffix.lower() not in CONVERT_SUFFIXES:
        raise UsageError(f"formato de saída não suportado: {target.suffix or '(sem extensão)'}")
    step = _save_step(target)
    options = {"quality": args.quality, "width": args.width, "height": args.height, "resample": args.resample,
               "depth": args.depth}
    options = {k: v for k, v in options.items() if v is not None}
    if args.opaque:
        options["transparent"] = False
    if options and step["id"] == "doc.save":
        raise UsageError("opções de exportação não valem para .opx")
    step["params"].update(options)
    with _session() as session:
        result = session.batch([{"id": "doc.open", "params": {"path": str(source)}}, step])
    if not result["ok"]:
        return _fail(result)
    _print_json({"ok": True, "input": str(source.resolve()), "output": result["results"][-1]["result"]["path"]})
    return 0


def cmd_info(args):
    with _session() as session:
        result = session.batch([{"id": "doc.open", "params": {"path": args.file}}])
        if not result["ok"]:
            return _fail(result)
        document = session.inspect()["document"]
    _print_json({"path": str(Path(args.file).resolve()), **{k: document[k] for k in (
        "width", "height", "ppi", "layers", "channels", "guides")}})
    return 0


def cmd_batch(args):
    source, target = Path(args.input).resolve(), Path(args.output).resolve()
    if not source.is_dir():
        raise UsageError(f"--in {args.input}: pasta não encontrada")
    if source == target and not args.in_place:
        raise UsageError("--out é a própria pasta de entrada: os originais seriam trocados (use --in-place)")
    steps = load_script(args.script)
    files = input_files(source)
    if not files:
        raise UsageError(f"nenhuma imagem em {source}")
    target.mkdir(parents=True, exist_ok=True)
    report, failures = [], 0
    with _session() as session:
        for path in files:
            entry = process(session, path, steps, output_path(path, target, args.format, args.suffix))
            if not entry["ok"]:
                failures += 1
                print(f"openpixstudio-cli: {path.name}: {entry['error']}", file=sys.stderr)
            report.append(entry)
    _print_json({"ok": failures == 0, "files": len(files), "failed": failures, "results": report})
    return 0 if failures == 0 else 1


def _roots(args):
    read = [str(Path(p).resolve()) for p in args.read_root or ()]
    for path in read + ([args.write_root] if args.write_root else []):
        if not Path(path).is_dir():
            raise UsageError(f"pasta não encontrada: {path}")
    write = str(Path(args.write_root).resolve()) if args.write_root else None
    if write and write not in read:
        read.append(write)  # o que se grava pode ser relido (ex.: abrir a imagem exportada)
    return {"read_roots": read, "write_root": write}


def cmd_serve(args):
    from ui.automation.protocol import serve

    with _session(args.bridge, **_roots(args)) as session:
        serve(session, sys.stdin.buffer, sys.stdout.buffer)
    return 0


def cmd_mcp(args):
    from ui.automation.protocol import mcp

    with _session(args.bridge, **_roots(args)) as session:
        mcp(session, sys.stdin.buffer, sys.stdout.buffer)
    return 0


# ---------------------------------------------------------------------------
# Argumentos
# ---------------------------------------------------------------------------

class _Parser(argparse.ArgumentParser):
    def error(self, message):
        raise UsageError(message)


BRIDGE_HELP = ("edita o documento da janela aberta do OpenPix Studio em vez de um motor próprio "
               "(ligue Editar › Preferências › Automação ou inicie o OpenPix Studio com --control)")


def build_parser():
    parser = _Parser(prog="openpixstudio-cli", description=f"{APP_NAME} sem janela: comandos, lotes e servidores "
                     "para automação e agentes de IA.")
    parser.add_argument("-V", "--version", action="version", version=f"{APP_NAME} {APP_VERSION}")
    sub = parser.add_subparsers(dest="command", metavar="SUBCOMANDO", parser_class=_Parser)

    p = sub.add_parser("commands", help="lista os comandos")
    p.add_argument("text", nargs="?", help="filtra por trecho do id, rótulo ou descrição")
    p.add_argument("--group", help="só um grupo (documento, camada, filtro…)")
    p.add_argument("--json", action="store_true", help="saída JSON completa")
    p.set_defaults(run=cmd_commands)

    p = sub.add_parser("describe", help="parâmetros de um comando")
    p.add_argument("id")
    p.add_argument("--json", action="store_true", help="saída JSON com o esquema")
    p.set_defaults(run=cmd_describe)

    p = sub.add_parser("info", help="tamanho, camadas, canais e guias de um arquivo (JSON)")
    p.add_argument("file")
    p.set_defaults(run=cmd_info)

    p = sub.add_parser("convert", help="abre um arquivo e exporta em outro formato")
    p.add_argument("input")
    p.add_argument("output", help=".png, .jpg, .tif, .bmp, .tga, .psd (com camadas), .pcx, .wbmp, "
                                  ".pbm/.pgm/.ppm/.pnm/.pam/.pfm, .hdr/.pic, .pxr, .cin, .dpx ou .opx")
    p.add_argument("--quality", type=int, choices=range(1, 101), metavar="1-100", help="qualidade JPEG")
    p.add_argument("--width", type=int, help="largura final (reamostra)")
    p.add_argument("--height", type=int, help="altura final (reamostra)")
    p.add_argument("--resample", choices=("bicubic", "bilinear", "nearest"))
    p.add_argument("--opaque", action="store_true", help="achata sobre branco")
    p.add_argument("--depth", type=int, choices=(8, 16), help="bits por canal no arquivo (16: .png, .tif, .psd)")
    p.set_defaults(run=cmd_convert)

    p = sub.add_parser("run", help="abre ou cria um documento, executa comandos e grava")
    p.add_argument("file", nargs="?", help="imagem ou projeto a abrir")
    p.add_argument("--new", metavar="LxA[:FUNDO]", help="documento novo, ex.: 1024x768:transparent")
    p.add_argument("--cmd", nargs="+", action="append", metavar=("ID", "CHAVE=VALOR"),
                   help="comando e parâmetros (repita para vários); ex.: --cmd effect.gaussian_blur radius=4")
    p.add_argument("--script", help="arquivo JSON com passos [{\"id\": ..., \"params\": {...}}]")
    p.add_argument("--out", help="exporta a imagem no fim (extensão de imagem; ex.: .png, .jpg, .tif, .pcx, .ppm, "
                                 ".hdr, .dpx)")
    p.add_argument("--save", help="salva o projeto no fim (.opx)")
    p.add_argument("--keep-going", action="store_true", help="continua depois de um passo com erro")
    p.add_argument("--quiet", action="store_true", help="sem relatório JSON (só o código de saída)")
    p.add_argument("--bridge", action="store_true", help=BRIDGE_HELP)
    p.set_defaults(run=cmd_run)

    p = sub.add_parser("batch", help="aplica os mesmos passos a cada imagem de uma pasta")
    p.add_argument("--script", required=True, help="arquivo JSON com os passos")
    p.add_argument("--in", dest="input", required=True, help="pasta de entrada")
    p.add_argument("--out", dest="output", required=True, help="pasta de saída (criada se faltar)")
    p.add_argument("--format", choices=EXPORT_FORMATS, help="formato de saída (padrão: o de entrada)")
    p.add_argument("--suffix", default="", help="acrescentado ao nome, ex.: -web")
    p.add_argument("--in-place", action="store_true", help="permite --out igual a --in")
    p.set_defaults(run=cmd_batch)

    for name, run, text in (("serve", cmd_serve, "servidor JSON por linha em stdin/stdout"),
                            ("mcp", cmd_mcp, "servidor MCP (stdio) para agentes de IA")):
        p = sub.add_parser(name, help=text)
        p.add_argument("--read-root", action="append", metavar="PASTA", help="pasta liberada para leitura (repita)")
        p.add_argument("--write-root", metavar="PASTA", help="pasta liberada para gravação (também fica legível)")
        p.add_argument("--bridge", action="store_true", help=BRIDGE_HELP)
        p.set_defaults(run=run)
    return parser


def _utf8_streams():
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except (AttributeError, ValueError):
            pass


def main(argv=None):
    _utf8_streams()
    parser = build_parser()
    try:
        args = parser.parse_args(argv)
        if not args.command:
            parser.print_help()
            return 2
        return args.run(args)
    except UsageError as error:
        print(f"openpixstudio-cli: {error}", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 130
    except (RuntimeError, CommandError) as error:  # motor ausente, outra ABI ou janela que recusou
        print(f"openpixstudio-cli: {error}", file=sys.stderr)
        return 1
