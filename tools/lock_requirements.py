"""Regera ui/requirements.txt, -build.txt e -docs.txt com hashes SHA-256.

As dependências Python ficam presas como as de C em third_party/README.md: versão
exata e hash de cada arquivo publicado. O pip entra no modo de conferência de hash
(`--require-hashes`, usado pelo condutor tools/openpixstudio.py) e recusa qualquer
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
    ("pyinstaller", "6.20.0", None, "empacotamento (tools/openpixstudio.py package)"),
    ("pyinstaller-hooks-contrib", "2026.10", None, "dependência de pyinstaller"),
    ("altgraph", "0.17.5", None, "dependência de pyinstaller"),
    ("packaging", "26.3", None, "dependência de pyinstaller"),
    ("setuptools", "84.2.1", None, "dependência de pyinstaller"),
    ("pefile", "2024.8.26", "sys_platform == 'win32'", "dependência de pyinstaller no Windows"),
    ("pywin32-ctypes", "0.2.3", "sys_platform == 'win32'", "dependência de pyinstaller no Windows"),
    ("macholib", "1.16.3", "sys_platform == 'darwin'", "dependência de pyinstaller no macOS"),
)
# Site da documentação (tools/openpixstudio.py docs): MkDocs Material e o plugin de idiomas.
DOCS = (
    ("mkdocs", "1.6.1", None, "gerador do site da documentação"),
    ("mkdocs-material", "9.8.2", None, "tema do site"),
    ("mkdocs-material-extensions", "1.3.1", None, "dependência do tema"),
    ("mkdocs-static-i18n", "1.3.1", None, "páginas em inglês, português e espanhol"),
    ("mkdocs-get-deps", "0.2.2", None, "dependência do mkdocs"),
    ("packaging", "26.3", None, "dependência do mkdocs (mesma versão de requirements-build.txt)"),
    ("Jinja2", "3.1.6", None, "dependência do mkdocs"),
    ("MarkupSafe", "3.0.4", None, "dependência de Jinja2"),
    ("Markdown", "3.11.4", None, "dependência do mkdocs"),
    ("pymdown-extensions", "14.0", None, "dependência do tema"),
    ("Pygments", "2.21.0", None, "realce de código no site"),
    ("PyYAML", "6.0.5", None, "dependência do mkdocs"),
    ("pyyaml_env_tag", "1.1", None, "dependência do mkdocs"),
    ("babel", "2.19.0", None, "datas e idiomas do tema"),
    ("backrefs", "8.3.2", None, "dependência de pymdown-extensions"),
    ("click", "8.5.1", None, "dependência do mkdocs"),
    ("colorama", "0.4.6", None, "dependência do mkdocs (cores no terminal)"),
    ("ghp-import", "2.1.0", None, "dependência do mkdocs"),
    ("mergedeep", "1.3.4", None, "dependência do mkdocs"),
    ("paginate", "0.5.7", None, "dependência do tema"),
    ("pathspec", "1.1.1", None, "dependência do mkdocs"),
    ("platformdirs", "4.15.1", None, "dependência de mkdocs-get-deps"),
    ("python-dateutil", "4.0.0", None, "dependência de ghp-import"),
    ("watchdog", "7.1.1", None, "dependência do mkdocs (modo --serve)"),
    ("requests", "2.34.2", None, "dependência do tema"),
    ("certifi", "2026.11.20", None, "dependência de requests"),
    ("charset-normalizer", "3.5.3", None, "dependência de requests"),
    ("idna", "3.22", None, "dependência de requests"),
    ("urllib3", "2.8.1", None, "dependência de requests"),
    ("tzdata", "2026.6", None, "dependência de babel no Windows"),
)

HEADER = """\
# GERADO por tools/lock_requirements.py: não edite à mão (mude PINS lá e rode de novo).
# Versões exatas com o SHA-256 de cada arquivo publicado: o pip recusa o que não bater.
"""


def hashes(name, version):
    url = f"https://pypi.org/pypi/{name}/{version}/json"
    request = urllib.request.Request(url, headers={"User-Agent": "openpixstudio-lock/1"})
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
    docs = HEADER + block(DOCS)
    (ROOT / "ui/requirements.txt").write_text(runtime, encoding="utf-8", newline="\n")
    (ROOT / "ui/requirements-build.txt").write_text(build, encoding="utf-8", newline="\n")
    (ROOT / "ui/requirements-docs.txt").write_text(docs, encoding="utf-8", newline="\n")
    print("ui/requirements.txt, -build.txt e -docs.txt regerados.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
