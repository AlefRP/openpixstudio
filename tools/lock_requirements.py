"""Regera ui/requirements.txt e ui/requirements-build.txt com hashes SHA-256.

As dependências Python ficam presas como as de C em third_party/README.md: versão
exata e hash de cada arquivo publicado. O pip entra no modo de conferência de hash
(`--require-hashes`, usado pelo condutor tools/alphapix.py) e recusa qualquer
arquivo diferente do que foi travado aqui, inclusive uma dependência transitiva
nova que não esteja na lista.

Para atualizar: mude a versão em PINS (e as transitivas que a versão nova pedir,
conferidas com `pip install` num ambiente limpo), rode

    python -B tools/lock_requirements.py

e confira o diff. Precisa de rede (lê https://pypi.org/pypi/<nome>/<versão>/json);
nada do projeto é enviado. Os hashes cobrem todos os arquivos da versão (rodas de
todas as plataformas e o sdist), então o mesmo arquivo serve a Windows, Linux e macOS.
"""

import json
from pathlib import Path
import sys
import urllib.request

ROOT = Path(__file__).resolve().parents[1]

# (nome, versão, marcador de ambiente ou None, por que está aqui)
RUNTIME = (
    ("PySide6-Essentials", "6.12.0", None, "interface Qt"),
    ("shiboken6", "6.12.0", None, "dependência de PySide6-Essentials"),
)
BUILD = (
    ("pyinstaller", "6.20.0", None, "empacotamento (tools/alphapix.py package)"),
    ("pyinstaller-hooks-contrib", "2026.10", None, "dependência de pyinstaller"),
    ("altgraph", "0.17.5", None, "dependência de pyinstaller"),
    ("packaging", "26.3", None, "dependência de pyinstaller"),
    ("setuptools", "84.2.1", None, "dependência de pyinstaller"),
    ("pefile", "2024.8.26", "sys_platform == 'win32'", "dependência de pyinstaller no Windows"),
    ("pywin32-ctypes", "0.2.3", "sys_platform == 'win32'", "dependência de pyinstaller no Windows"),
    ("macholib", "1.16.3", "sys_platform == 'darwin'", "dependência de pyinstaller no macOS"),
)

HEADER = """\
# GERADO por tools/lock_requirements.py: não edite à mão (mude PINS lá e rode de novo).
# Versões exatas com o SHA-256 de cada arquivo publicado: o pip recusa o que não bater.
"""


def hashes(name, version):
    url = f"https://pypi.org/pypi/{name}/{version}/json"
    request = urllib.request.Request(url, headers={"User-Agent": "alphapix-lock/1"})
    with urllib.request.urlopen(request, timeout=60) as response:
        release = json.load(response)
    digests = sorted({f["digests"]["sha256"] for f in release["urls"] if not f.get("yanked")})
    if not digests:
        raise SystemExit(f"{name}=={version}: nenhum arquivo publicado")
    return digests


def block(pins):
    lines = []
    for name, version, marker, why in pins:
        spec = f"{name}=={version}" + (f" ; {marker}" if marker else "")
        digests = hashes(name, version)
        lines.append(f"# {why}")
        lines.append(spec + " \\")
        lines.extend(f"    --hash=sha256:{d}" + (" \\" if i + 1 < len(digests) else "")
                     for i, d in enumerate(digests))
    return "\n".join(lines) + "\n"


def main():
    runtime = HEADER + block(RUNTIME)
    build = HEADER + "-r requirements.txt\n" + block(BUILD)
    (ROOT / "ui/requirements.txt").write_text(runtime, encoding="utf-8", newline="\n")
    (ROOT / "ui/requirements-build.txt").write_text(build, encoding="utf-8", newline="\n")
    print("ui/requirements.txt e ui/requirements-build.txt regerados.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
