"""O contrato da ABI C (qx_*) bate com as declarações ctypes de ui/native.py.

Análise pura de texto: não importa ui/native e não compila a biblioteca. O lado C
aceita duas formas de exportação em src/bridge/*.c:

  - a macro QX_API(ret, name, (args)) — ex.: QX_API(int, qx_open, (Bridge *b, const char *path));
  - protótipos QX_EXPORT (bridge_layers.c), cuja definição segue no mesmo arquivo.

No lado Python, ui/native.py vincula cada qx_X pela entrada X de _SIGNATURES,
(restype, [argtypes]); na carga, tudo exceto "create" recebe um handle c_void_p
implícito na frente:  f.argtypes = args if name == "create" else [C.c_void_p] + args.

A tabela de normalização de tipos fica em _BASE_TYPES/_allowed_ctypes e pode ser
estendida: tipo C não coberto derruba o teste pedindo o acréscimo da tabela —
jamais mudar o código C ou o ui/native.py para o teste passar.
"""

import ast
import re
import unittest
from collections import namedtuple
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BRIDGE_DIR = ROOT / "src" / "bridge"
NATIVE_PY = ROOT / "ui" / "native.py"
INTERNAL_H = BRIDGE_DIR / "bridge_internal.h"

# Funções vinculadas à mão em Engine.__init__ (restype e chamada sem handle, em
# ui/native.py); não entram no dicionário _SIGNATURES.
MANUAL = {"abi_version"}

# nome sem o prefixo qx_, arquivo, linha, tipo de retorno cru, [(tipo, nome) dos argumentos]
_CFunc = namedtuple("_CFunc", "short file line ret args")


# ---------------------------------------------------------------------------
# Lado C: varredura de src/bridge/*.c
# ---------------------------------------------------------------------------

def _strip_comments(text):
    """Troca comentários // e /* */ por espaços (preservando quebras de linha); mantém strings intactas."""
    out = []
    i, n = 0, len(text)
    while i < n:
        ch = text[i]
        if ch in ('"', "'"):
            j = i + 1
            while j < n:
                if text[j] == "\\":
                    j += 2
                    continue
                if text[j] == ch:
                    break
                j += 1
            out.append(text[i:min(j + 1, n)])
            i = j + 1
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(c if c == "\n" else " " for c in text[i:j]))
            i = j
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def _balanced(text, start):
    """start é o índice de '('; devolve (conteúdo entre parênteses, índice do ')' correspondente)."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return text[start + 1:i], i
    raise ValueError("parênteses não balanceados")


def _split_top(text):
    """Divide em vírgulas de nível superior (ignora vírgulas dentro de parênteses aninhados)."""
    parts, depth, current = [], 0, []
    for ch in text:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            parts.append("".join(current))
            current = []
        else:
            current.append(ch)
    parts.append("".join(current))
    return [p.strip() for p in parts]


def _split_params(param_list):
    """Divide a lista de parâmetros C em pares (tipo, nome); 'void' ou vazio = zero parâmetros."""
    param_list = param_list.strip()
    if not param_list or param_list == "void":
        return []
    params = []
    for raw in _split_top(param_list):
        m = re.match(r"^(?P<type>.*?)(?P<name>[A-Za-z_]\w*)\s*$", raw, re.DOTALL)
        if not m or not m.group("type").strip():
            raise ValueError(f"parâmetro C inválido: {raw!r}")
        params.append((" ".join(m.group("type").split()), m.group("name")))
    return params


def _scan_bridge():
    """Percorre src/bridge/*.c e devolve ({nome sem qx_: _CFunc}, lista de problemas de forma)."""
    funcs = {}
    errors = []
    for path in sorted(BRIDGE_DIR.glob("*.c")):
        text = _strip_comments(path.read_text(encoding="utf-8"))

        def record(full_name, line, ret, args):
            if not full_name.startswith("qx_"):
                errors.append(f"{path.name}:{line}: nome exportado {full_name!r} não segue a convenção qx_")
                return
            short = full_name[3:]
            if short in funcs:
                previous = funcs[short]
                errors.append(
                    f"{path.name}:{line}: qx_{short} declarado de novo "
                    f"(já em {previous.file}:{previous.line})")
                return
            funcs[short] = _CFunc(short, path.name, line, ret, args)

        # forma 1: macro QX_API(ret, name, (args)) — args é a lista de parâmetros entre parênteses
        for m in re.finditer(r"\bQX_API\s*\(", text):
            line = text.count("\n", 0, m.start()) + 1
            content, _ = _balanced(text, m.end() - 1)
            parts = _split_top(content)
            if len(parts) != 3:
                errors.append(
                    f"{path.name}:{line}: QX_API esperava 3 argumentos (ret, name, args), "
                    f"encontrou {len(parts)}: {content!r}")
                continue
            ret, name, args_src = (p.strip() for p in parts)
            if not (args_src.startswith("(") and args_src.endswith(")")):
                errors.append(f"{path.name}:{line}: argumentos de QX_API não entre parênteses: {args_src!r}")
                continue
            try:
                args = _split_params(args_src[1:-1])
            except ValueError as exc:
                errors.append(f"{path.name}:{line}: {exc}")
                continue
            record(name, line, ret, args)

        # forma 2: protótipos QX_EXPORT <ret> qx_nome(args); — a definição segue sem o modificador
        for m in re.finditer(r"\bQX_EXPORT\b", text):
            line = text.count("\n", 0, m.start()) + 1
            paren = text.find("(", m.end())
            if paren < 0:
                errors.append(f"{path.name}:{line}: QX_EXPORT sem parênteses")
                continue
            head = re.match(r"^(?P<ret>.*?)\s*(?P<name>qx_\w+)$", text[m.end():paren].strip(), re.DOTALL)
            if not head:
                errors.append(
                    f"{path.name}:{line}: declaração QX_EXPORT em formato inesperado: "
                    f"{text[m.end():paren].strip()!r}")
                continue
            args_src, _ = _balanced(text, paren)
            try:
                args = _split_params(args_src)
            except ValueError as exc:
                errors.append(f"{path.name}:{line}: {exc}")
                continue
            record(head.group("name"), line, head.group("ret").strip(), args)
    return funcs, errors


# ---------------------------------------------------------------------------
# Lado Python: leitura de ui/native.py sem importá-lo
# ---------------------------------------------------------------------------

def _ctypes_name(node):
    """Mapeia um nó ast para o nome canônico do tipo: 'c_int', 'POINTER(c_float)' ou None."""
    if isinstance(node, ast.Constant) and node.value is None:
        return None
    if isinstance(node, ast.Attribute):
        owner = node.value
        if not (isinstance(owner, ast.Name) and owner.id == "C"):
            raise ValueError(f"linha {node.lineno}: atributo {node.attr!r} não pertence a C (ctypes)")
        return node.attr
    if isinstance(node, ast.Call):
        func = node.func
        if (isinstance(func, ast.Attribute) and func.attr == "POINTER"
                and isinstance(func.value, ast.Name) and func.value.id == "C"
                and len(node.args) == 1 and not node.keywords):
            inner = _ctypes_name(node.args[0])
            if inner is None:
                raise ValueError(f"linha {node.lineno}: POINTER(None) não faz sentido")
            return f"POINTER({inner})"
    raise ValueError(f"linha {getattr(node, 'lineno', '?')}: expressão ctypes não suportada: {ast.dump(node)}")


def _eval_argtypes(node):
    """Avalia a expressão dos argtypes: lista literal, [x] * n e concatenações dessas."""
    if isinstance(node, ast.List):
        return [_ctypes_name(elt) for elt in node.elts]
    if isinstance(node, ast.BinOp) and isinstance(node.op, ast.Add):
        return _eval_argtypes(node.left) + _eval_argtypes(node.right)
    if isinstance(node, ast.BinOp) and isinstance(node.op, ast.Mult):
        for items_src, count_src in ((node.left, node.right), (node.right, node.left)):
            if (isinstance(items_src, ast.List) and isinstance(count_src, ast.Constant)
                    and isinstance(count_src.value, int) and not isinstance(count_src.value, bool)
                    and count_src.value >= 0):
                return [_ctypes_name(elt) for elt in items_src.elts] * count_src.value
    raise ValueError(f"linha {getattr(node, 'lineno', '?')}: expressão de argtypes não suportada: {ast.dump(node)}")


def _parse_native():
    """Lê ui/native.py como texto: devolve (ABI_VERSION, {nome: (restype, [argtypes], linha)})."""
    tree = ast.parse(NATIVE_PY.read_text(encoding="utf-8"), filename=str(NATIVE_PY))
    abi = signatures = None
    for node in tree.body:
        if not isinstance(node, ast.Assign) or len(node.targets) != 1:
            continue
        target = node.targets[0]
        if not isinstance(target, ast.Name):
            continue
        if target.id == "ABI_VERSION":
            value = node.value
            if not (isinstance(value, ast.Constant) and isinstance(value.value, int)
                    and not isinstance(value.value, bool)):
                raise ValueError(f"ABI_VERSION (linha {node.lineno}) não é um inteiro")
            abi = value.value
        elif target.id == "_SIGNATURES":
            signatures = node.value
    if abi is None:
        raise ValueError("ABI_VERSION = <int> não encontrado em ui/native.py")
    if not isinstance(signatures, ast.Dict):
        raise ValueError("_SIGNATURES = {...} não encontrado em ui/native.py")
    result = {}
    for key, value in zip(signatures.keys, signatures.values):
        if not (isinstance(key, ast.Constant) and isinstance(key.value, str)):
            raise ValueError(f"linha {key.lineno}: chave de _SIGNATURES não é string")
        name = key.value
        if name in result:
            raise ValueError(f"linha {key.lineno}: entrada {name!r} repetida em _SIGNATURES")
        if not (isinstance(value, ast.Tuple) and len(value.elts) == 2):
            raise ValueError(f"linha {value.lineno}: entrada {name!r} não é a tupla (restype, [argtypes])")
        result[name] = (_ctypes_name(value.elts[0]), _eval_argtypes(value.elts[1]), key.lineno)
    return abi, result


# ---------------------------------------------------------------------------
# Tabela de normalização de tipos (C -> ctypes)
# ---------------------------------------------------------------------------

# Tipos base C (sem ponteiro) -> ctypes. Extenda aqui se src/bridge mudar de tipo.
_BASE_TYPES = {
    "int": "c_int",
    "float": "c_float",
    "double": "c_double",
    "size_t": "c_size_t",
    "unsigned char": "c_ubyte",
    "uint8_t": "c_ubyte",
    "uint32_t": "c_uint32",
    "unsigned": "c_uint",  # qx_pixels_since: número do quadro (entra e sai)
    "unsigned int": "c_uint",
}


def _normalize_c_type(raw):
    """Remove 'const' e espaços redundantes: 'const uint8_t *' -> 'uint8_t *'."""
    return " ".join(word for word in raw.split() if word != "const")


def _split_pointer(norm):
    """('uint8_t *', 1) / ('int', 0): tipo base sem ponteiros e profundidade de ponteiros."""
    depth = norm.count("*")
    return " ".join(norm.replace("*", " ").split()), depth


def _allowed_ctypes(norm, is_return):
    """Conjunto de nomes ctypes aceitos para um tipo C normalizado; None = tabela não cobre."""
    if is_return and norm == "void":
        return {None}
    base, depth = _split_pointer(norm)
    if depth == 0:
        return {_BASE_TYPES[base]} if base in _BASE_TYPES else None
    if base == "Bridge":
        return {"c_void_p"}
    if base == "char":
        return {"c_char_p", "c_void_p"}
    if base not in _BASE_TYPES:
        return None
    scalar = _BASE_TYPES[base]
    if base in ("unsigned char", "uint8_t"):
        # Extensão observada em src/bridge: buffer de bytes de entrada viaja como c_char_p
        # (insert_rgba, clipboard_set, selection_set, text_layer_put) ou opaco como c_void_p.
        return {f"POINTER({scalar})", "c_char_p", "c_void_p"}
    # Qualquer ponteiro C também pode aparecer como c_void_p (buffers opacos).
    return {f"POINTER({scalar})", "c_void_p"}


def _fmt_args(args):
    return ", ".join(f"{ctype} {name}" for ctype, name in args) if args else "void"


# ---------------------------------------------------------------------------
# Testes
# ---------------------------------------------------------------------------

class AbiContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.c_funcs, cls.c_errors = _scan_bridge()
        cls.py_abi, cls.py_sigs = _parse_native()

    def test_every_qx_function_has_an_entry_and_vice_versa(self):
        if self.c_errors:
            self.fail("\n".join(self.c_errors))
        problems = []
        declared = set(self.py_sigs)
        for name in sorted(set(self.c_funcs) - MANUAL - declared):
            func = self.c_funcs[name]
            problems.append(
                f"qx_{name} ({func.file}:{func.line}): função C sem entrada {name!r} em _SIGNATURES")
        for name in sorted(declared - set(self.c_funcs)):
            problems.append(
                f"{name!r} (ui/native.py:{self.py_sigs[name][2]}): entrada sem função qx_{name} em src/bridge/*.c")
        for name in sorted(MANUAL & declared):
            problems.append(
                f"{name!r} (ui/native.py:{self.py_sigs[name][2]}): qx_{name} é vinculada à mão em "
                "Engine.__init__; remova a entrada de _SIGNATURES")
        if problems:
            self.fail("\n".join(problems))

    def test_abi_version_matches_the_bridge(self):
        header = INTERNAL_H.read_text(encoding="utf-8")
        m = re.search(r"^\s*#define\s+QX_ABI_VERSION\s+(\d+)\b", header, re.MULTILINE)
        if not m:
            self.fail(f"QX_ABI_VERSION não encontrado em {INTERNAL_H}")
        c_version = int(m.group(1))
        self.assertEqual(
            self.py_abi, c_version,
            f"ABI_VERSION = {self.py_abi} em ui/native.py difere de "
            f"QX_ABI_VERSION = {c_version} em src/bridge/bridge_internal.h")

    def test_arity_and_implicit_handle(self):
        problems = []
        for name in sorted(MANUAL):
            func = self.c_funcs.get(name)
            if func is None:
                problems.append(f"qx_{name}: listada em MANUAL mas não encontrada em src/bridge/*.c")
            elif func.args:
                problems.append(
                    f"qx_{name} ({func.file}:{func.line}): vinculada à mão sem argumentos, "
                    f"mas o C declara {len(func.args)}: {_fmt_args(func.args)}")
        for name, func in sorted(self.c_funcs.items()):
            if name in MANUAL:
                continue
            entry = self.py_sigs.get(name)
            if entry is None:
                continue  # falta no dicionário: já relatado em test_every_qx_function_has_an_entry
            _, argtypes, py_line = entry
            where = f"qx_{name} ({func.file}:{func.line} / ui/native.py:{py_line})"
            if name == "create":
                if func.args:
                    problems.append(
                        f"{where}: qx_create não recebe handle e deveria ter 0 argumentos, "
                        f"encontrou {len(func.args)}: {_fmt_args(func.args)}")
                if argtypes:
                    problems.append(f"{where}: _SIGNATURES['create'] deveria ter argtypes [], encontrou {argtypes}")
                continue
            if len(func.args) != len(argtypes) + 1:
                problems.append(
                    f"{where}: a função C tem {len(func.args)} argumento(s) ({_fmt_args(func.args)}), "
                    f"mas _SIGNATURES[{name!r}] declara {len(argtypes)} argtype(s) + 1 handle implícito "
                    f"= {len(argtypes) + 1}")
                continue
            base, depth = _split_pointer(_normalize_c_type(func.args[0][0]))
            if base != "Bridge" or depth != 1:
                problems.append(
                    f"{where}: o primeiro argumento C deveria ser o handle 'Bridge *', "
                    f"encontrou '{func.args[0][0]} {func.args[0][1]}'")
        if problems:
            self.fail("\n".join(problems))

    def test_types_match(self):
        problems = []
        for name in sorted(MANUAL):
            func = self.c_funcs.get(name)
            if func is None:
                continue  # já relatado em test_arity_and_implicit_handle
            if _normalize_c_type(func.ret) != "int":
                problems.append(
                    f"qx_{name} ({func.file}:{func.line}): a vinculação à mão usa restype c_int, "
                    f"mas o retorno C é '{func.ret}'")
        for name, func in sorted(self.c_funcs.items()):
            if name in MANUAL:
                continue
            entry = self.py_sigs.get(name)
            if entry is None:
                continue  # já relatado em test_every_qx_function_has_an_entry
            restype, argtypes, py_line = entry
            where = f"qx_{name} ({func.file}:{func.line} / ui/native.py:{py_line})"
            allowed = _allowed_ctypes(_normalize_c_type(func.ret), is_return=True)
            if allowed is None:
                problems.append(
                    f"{where}: tipo de retorno C '{func.ret}' não coberto pela tabela "
                    "(estenda _BASE_TYPES/_allowed_ctypes neste teste)")
            elif restype not in allowed:
                problems.append(
                    f"{where}: retorno C '{func.ret}' espera um de "
                    f"{sorted(allowed, key=str)}, encontrado {restype!r}")
            for index, (ctype, cname) in enumerate(func.args[1:], start=1):
                # o argumento 0 é o handle Bridge *, já conferido na aridade
                if index - 1 >= len(argtypes):
                    continue  # aridade já relatada em test_arity_and_implicit_handle
                found = argtypes[index - 1]
                allowed = _allowed_ctypes(_normalize_c_type(ctype), is_return=False)
                if allowed is None:
                    problems.append(
                        f"{where}: argumento {index} '{ctype} {cname}' não coberto pela tabela "
                        "(estenda _BASE_TYPES/_allowed_ctypes neste teste)")
                elif found not in allowed:
                    problems.append(
                        f"{where}: argumento {index} '{ctype} {cname}' espera um de "
                        f"{sorted(allowed, key=str)}, encontrado {found!r}")
        if problems:
            self.fail("\n".join(problems))


if __name__ == "__main__":
    unittest.main()
