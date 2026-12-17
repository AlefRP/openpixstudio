#!/usr/bin/env python3
"""Condutor do OpenPix Studio: preparar, compilar, executar, verificar, empacotar e documentar.

Um só caminho para os três sistemas. Os envoltórios (`tools/*.ps1`, `tools/*.sh` e os
scripts da raiz, como `open-pix-studio.cmd` e `./open-pix-studio.sh`) apenas localizam o
Python e chamam este arquivo;
nada de lógica repetida em três dialetos de script.

Roda no Python do sistema, sem dependência nenhuma: é ele quem cria o ambiente
virtual. As pastas geradas ficam fora da árvore do projeto, no mesmo lugar que
`ui/paths.py` calcula (`OPENPIXSTUDIO_WORK_DIR` troca o caminho).

    python tools/openpixstudio.py --help
"""

import argparse
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import time
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
TOOLS = PROJECT / "tools"
WINDOWS = sys.platform == "win32"
MACOS = sys.platform == "darwin"
LINUX = not WINDOWS and not MACOS

# O nome do arquivo tem de bater com ui/paths.py (o CMake tira o prefixo "lib").
LIBRARY_NAME = (
    "openpixstudio_native.dll" if WINDOWS
    else "openpixstudio_native.dylib" if MACOS
    else "openpixstudio_native.so"
)
SYSTEM_NAME = "windows" if WINDOWS else "macos" if MACOS else "linux"
# A DLL carregada por uma janela aberta não pode ser sobrescrita; só no Windows.
LIBRARY_BUSY = re.compile(r"openpixstudio_native\.dll.*(Permission denied|Access is denied)", re.IGNORECASE)


def fail(message):
    print(f"OpenPix Studio: {message}", file=sys.stderr)
    raise SystemExit(1)


def step(name):
    print(f"== {name}", flush=True)


# ---------------------------------------------------------------------------
# Área externa (a mesma de ui/paths.py)
# ---------------------------------------------------------------------------


def _work_directory():
    override = os.environ.get("OPENPIXSTUDIO_WORK_DIR")
    if override:
        directory = Path(override).expanduser()
        if not directory.is_absolute():
            fail("OPENPIXSTUDIO_WORK_DIR precisa ser um caminho absoluto.")
    else:
        identity = str(PROJECT).replace("\\", "/").lower()
        key = hashlib.sha256(identity.encode("utf-8")).hexdigest()[:12]
        if WINDOWS:
            base = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData/Local"))
        elif MACOS:
            base = Path.home() / "Library/Caches"
        else:
            base = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache"))
        directory = base / "OpenPixStudio/workspaces" / key
    directory = directory.resolve()
    if directory.is_relative_to(PROJECT):
        fail("os arquivos gerados têm de ficar fora da árvore do projeto.")
    return directory


class Workspace:
    """Caminhos da área externa; nenhum deles fica dentro do projeto."""

    def __init__(self):
        self.work = _work_directory()
        self.build = self.work / "build"
        self.debug_build = self.work / "build-debug"  # sem NDEBUG: invariantes conferidas
        self.venv = self.work / "venv"
        self.artifacts = self.work / "artifacts"
        self.desktop = self.work / "desktop"
        binaries = self.venv / ("Scripts" if WINDOWS else "bin")
        self.python = binaries / ("python.exe" if WINDOWS else "python")
        # Janela sem console: no Windows é outro executável; nos demais o mesmo.
        self.pythonw = binaries / "pythonw.exe" if WINDOWS else self.python
        self.library = self.build / "src/bridge" / LIBRARY_NAME
        os.environ["OPENPIXSTUDIO_WORK_DIR"] = str(self.work)
        os.environ["PYTHONDONTWRITEBYTECODE"] = "1"

    def ready(self):
        return self.python.exists() and self.library.exists()

    def variables(self):
        return {
            "ProjectDir": PROJECT,
            "Version": app_version(),
            "WorkDir": self.work,
            "BuildDir": self.build,
            "DebugBuildDir": self.debug_build,
            "VenvDir": self.venv,
            "ArtifactsDir": self.artifacts,
            "DesktopDir": self.desktop,
            "Python": self.python,
            "Pythonw": self.pythonw,
            "Library": self.library,
        }


# ---------------------------------------------------------------------------
# Processos
# ---------------------------------------------------------------------------


def run(command, *, cwd=PROJECT, env=None, check=True, capture=False, merge=True, quiet=False):
    """Executa um programa externo; devolve (código, saída) quando `capture`.

    Com `merge`, a saída de erro entra na capturada (log de compilação); sem ele,
    a saída de erro continua na do terminal e o que volta é só a saída padrão.
    """
    command = [str(part) for part in command]
    stream = subprocess.PIPE if capture else (subprocess.DEVNULL if quiet else None)
    errors = (subprocess.STDOUT if merge else None) if capture else stream
    result = subprocess.run(
        command, cwd=str(cwd), env=env, stdout=stream, stderr=errors,
        text=True, encoding="utf-8", errors="replace",
    )
    if check and result.returncode != 0:
        if capture and result.stdout:
            print("\n".join(result.stdout.splitlines()[-30:]), file=sys.stderr)
        fail(f"falhou ({result.returncode}): {' '.join(command[:3])} …")
    return result.returncode, result.stdout or ""


def base_python():
    """O interpretador por trás de um ambiente virtual ativo (criar um venv a
    partir de outro venv falha no Windows)."""
    return getattr(sys, "_base_executable", None) or sys.executable


def cmake_generator(build):
    """Ninja quando existir. Um gerador de várias configurações mudaria o caminho
    da biblioteca que ui/paths.py espera, então no Windows o Ninja é obrigatório."""
    if (build / "CMakeCache.txt").exists():
        return []  # o gerador já está gravado no cache
    if shutil.which("ninja"):
        return ["-G", "Ninja"]
    if WINDOWS:
        fail("Ninja não encontrado no PATH (instale o Ninja ou use `pip install ninja`).")
    return []  # Make: também é de uma configuração só


# ---------------------------------------------------------------------------
# Preparar
# ---------------------------------------------------------------------------


def create_venv(ws):
    if ws.python.exists():
        return
    step("Ambiente Python")
    ws.work.mkdir(parents=True, exist_ok=True)
    run([base_python(), "-B", "-m", "venv", ws.venv])
    if not ws.python.exists():
        fail("não foi possível criar o ambiente virtual.")


def install_requirements(ws, name):
    run([ws.python, "-B", "-m", "pip", "install", "--disable-pip-version-check",
         "--require-hashes", "-r", PROJECT / "ui" / name])


def configure(build, *, build_type="Release", werror=False, quiet=True):
    arguments = ["cmake", "-S", PROJECT, "-B", build, *cmake_generator(build),
                 f"-DCMAKE_BUILD_TYPE={build_type}", "-DOPENPIXSTUDIO_BUILD_BRIDGE=ON",
                 "-DOPENPIXSTUDIO_BUILD_TESTS=ON", f"-DOPENPIXSTUDIO_WERROR={'ON' if werror else 'OFF'}"]
    run(arguments, quiet=quiet)


def build_targets(build, targets=(), *, check=True):
    arguments = ["cmake", "--build", build]
    for target in targets:
        arguments += ["--target", target]
    return run(arguments, check=check, capture=not check)


def update_engine(ws):
    """Recompila o motor antes de abrir o programa.

    Uma janela aberta prende a DLL no Windows: nesse caso avisa e segue com a
    última versão compilada. Qualquer outro erro interrompe.
    """
    code, log = build_targets(ws.build, ["openpixstudio_native"], check=False)
    if code == 0:
        return
    if WINDOWS and LIBRARY_BUSY.search(log or ""):
        print("OpenPix Studio: o motor está em uso por outra janela; abrindo com a última versão "
              "compilada. Feche as janelas antigas para atualizá-lo.", file=sys.stderr)
        return
    print("\n".join((log or "").splitlines()[-30:]), file=sys.stderr)
    fail("não foi possível atualizar o motor nativo.")


def setup(ws, *, quiet=False):
    create_venv(ws)
    if not quiet:
        step("Dependências da interface")
    install_requirements(ws, "requirements.txt")
    if not quiet:
        step("Motor nativo")
    configure(ws.build)
    build_targets(ws.build, ["openpixstudio_native"])
    return ws


def ensure_ready(ws):
    """Ambiente e motor em dia, sem refazer o que já existe."""
    if not ws.ready():
        setup(ws, quiet=True)
    else:
        update_engine(ws)


# ---------------------------------------------------------------------------
# Comandos
# ---------------------------------------------------------------------------


def command_setup(ws, args):
    setup(ws)
    print(f"OpenPix Studio: ambiente em {ws.work}")
    return 0


def command_build(ws, args):
    build = ws.debug_build if args.debug else ws.build
    configure(build, build_type="Debug" if args.debug else "Release", werror=args.werror, quiet=False)
    build_targets(build, args.target or ())
    return 0


def command_run(ws, args):
    ensure_ready(ws)
    command = [str(ws.pythonw if not args.wait else ws.python), "-B", "-m", "ui", *args.arguments]
    if args.wait:
        return subprocess.call(command, cwd=str(PROJECT))
    options = {"cwd": str(PROJECT)}
    if WINDOWS:
        options["creationflags"] = 0x00000008 | 0x00000200  # DETACHED_PROCESS | NEW_PROCESS_GROUP
    else:
        options["start_new_session"] = True
        options["stdout"] = options["stderr"] = subprocess.DEVNULL
    subprocess.Popen(command, **options)
    return 0


def command_cli(ws, args):
    ensure_ready(ws)
    return subprocess.call([str(ws.python), "-B", "-m", "ui.cli", *args.arguments], cwd=str(PROJECT))


def command_check(ws, args):
    """As mesmas verificações nos três sistemas, parando na primeira falha."""
    if not ws.python.exists() or not (ws.build / "CMakeCache.txt").exists():
        setup(ws, quiet=True)
    step("Fronteiras dos módulos")
    run([ws.python, "-B", TOOLS / "check_architecture.py"])
    step("Motor nativo (avisos como erro)")
    configure(ws.build, werror=True)
    build_targets(ws.build)
    step("Testes nativos")
    run(["ctest", "--test-dir", ws.build, "--output-on-failure"])
    step("Testes nativos no build de depuração (invariantes)")
    configure(ws.debug_build, build_type="Debug", werror=True)
    build_targets(ws.debug_build)
    run(["ctest", "--test-dir", ws.debug_build, "--output-on-failure"])
    step("Interface Qt e fronteira Python/C")
    environment = {**os.environ, "QT_QPA_PLATFORM": "offscreen"}
    run([ws.python, "-B", "-m", "unittest", "discover", "-s", PROJECT / "tests", "-p", "test_*.py"],
        env=environment)
    print("OpenPix Studio: todas as verificações passaram.")
    return 0


def command_bench(ws, args):
    """Banco de medição: não é teste e não falha por lentidão."""
    if not (ws.build / "CMakeCache.txt").exists():
        setup(ws, quiet=True)
    configure(ws.build)
    build_targets(ws.build, ["openpixstudio_bench"])
    name = "openpixstudio_bench.exe" if WINDOWS else "openpixstudio_bench"
    found = next((p for p in ws.build.rglob(name) if p.is_file()), None)
    if not found:
        fail(f"{name} não foi encontrado no build.")
    sides = [side for side in re.split(r"[,; ]+", args.sides) if side]
    code, output = run([found, *sides, "--reps", str(args.reps)], capture=True, merge=False)
    directory = ws.artifacts / "bench"
    directory.mkdir(parents=True, exist_ok=True)
    report = directory / time.strftime("bench-%Y%m%d-%H%M.json")
    report.write_text(output, encoding="utf-8")
    print(report)
    print(output)
    return 0


def command_paths(ws, args):
    variables = ws.variables()
    if args.format == "powershell":
        quote = lambda value: str(value).replace("'", "''")  # noqa: E731
        for name, value in variables.items():
            print(f"$OpenPixStudio{name} = '{quote(value)}'")
        print(f"$env:OPENPIXSTUDIO_WORK_DIR = '{quote(ws.work)}'")
        print("$env:PYTHONDONTWRITEBYTECODE = '1'")
    elif args.format == "sh":
        for name, value in variables.items():
            key = "OPENPIXSTUDIO_" + re.sub(r"(?<!^)(?=[A-Z])", "_", name).upper()
            print("{0}='{1}'; export {0}".format(key, str(value).replace("'", "'\\''")))
        print("PYTHONDONTWRITEBYTECODE=1; export PYTHONDONTWRITEBYTECODE")
    elif args.format == "env":
        for name, value in variables.items():
            print("OPENPIXSTUDIO_" + re.sub(r"(?<!^)(?=[A-Z])", "_", name).upper() + f"={value}")
    elif args.format == "json":
        print(json.dumps({name: str(value) for name, value in variables.items()}, indent=2))
    else:
        for name, value in variables.items():
            print(f"{name:14} {value}")
    return 0


# ---------------------------------------------------------------------------
# Empacotar
# ---------------------------------------------------------------------------


def app_version():
    """Versão lida de ui/brand.py sem importar Qt."""
    text = (PROJECT / "ui/brand.py").read_text(encoding="utf-8")
    found = re.search(r'APP_VERSION\s*=\s*"([^"]+)"', text)
    if not found:
        fail("não foi possível ler APP_VERSION de ui/brand.py.")
    return found[1]


def build_icons(ws):
    icons = ws.artifacts / "icons"
    # Desenha a marca sem precisar de tela (o Qt só serve para rasterizar o SVG).
    run([ws.python, "-B", TOOLS / "gen_app_icon.py", "--output-dir", icons],
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"}, quiet=True)
    name = "open-pix-studio.ico" if WINDOWS else "open-pix-studio.icns" if MACOS else "open-pix-studio.png"
    return icons, icons / name


DESKTOP_ENTRY = """\
[Desktop Entry]
Type=Application
Name=OpenPix Studio
GenericName=Editor de imagens
Comment=Editor de imagens com motor C11 e interface Qt 6
Exec={exec} %F
Icon=openpixstudio
Terminal=false
Categories=Graphics;2DGraphics;RasterGraphics;
MimeType=application/x-openpixstudio;image/png;image/jpeg;image/tiff;image/bmp;
StartupWMClass=OpenPixStudio
"""

INSTALL_SH = """\
#!/bin/sh
# Instala o OpenPix Studio para o usuário atual (nada de root, nada fora de ~/.local).
# Desinstalar: apague ~/.local/share/openpixstudio, ~/.local/bin/openpixstudio,
# ~/.local/share/applications/openpixstudio.desktop e o ícone em ~/.local/share/icons.
set -e
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
prefix="${XDG_DATA_HOME:-$HOME/.local/share}"
mkdir -p "$prefix/openpixstudio" "$HOME/.local/bin" "$prefix/applications" \\
         "$prefix/icons/hicolor/256x256/apps"
cp -a "$here/." "$prefix/openpixstudio/"
ln -sf "$prefix/openpixstudio/OpenPixStudio" "$HOME/.local/bin/openpixstudio"
ln -sf "$prefix/openpixstudio/openpixstudio-cli" "$HOME/.local/bin/openpixstudio-cli"
cp "$here/openpixstudio.png" "$prefix/icons/hicolor/256x256/apps/openpixstudio.png"
sed "s|^Exec=.*|Exec=$prefix/openpixstudio/OpenPixStudio %F|" "$here/openpixstudio.desktop" \\
    > "$prefix/applications/openpixstudio.desktop"
command -v update-desktop-database >/dev/null 2>&1 && \\
    update-desktop-database "$prefix/applications" || true
echo "OpenPix Studio instalado em $prefix/openpixstudio (atalho: ~/.local/bin/openpixstudio)."
"""


def package_linux(ws, application, icons, version):
    """Pasta pronta com atalho .desktop e ícone, compactada em .tar.gz."""
    (application / "openpixstudio.desktop").write_text(
        DESKTOP_ENTRY.format(exec="OpenPixStudio"), encoding="utf-8", newline="\n")
    shutil.copy2(icons / "open-pix-studio.png", application / "openpixstudio.png")
    installer = application / "instalar.sh"
    installer.write_text(INSTALL_SH, encoding="utf-8", newline="\n")
    installer.chmod(0o755)
    ws.artifacts.mkdir(parents=True, exist_ok=True)
    archive = ws.artifacts / f"OpenPixStudio-{version}-linux-{platform.machine()}.tar.gz"
    with tarfile.open(archive, "w:gz") as tar:
        tar.add(application, arcname="OpenPixStudio")
    return archive


def package_macos(ws, bundle, version):
    """Imagem de disco com o .app e um atalho para /Applications."""
    staging = ws.work / "package/dmg"
    shutil.rmtree(staging, ignore_errors=True)
    staging.mkdir(parents=True)
    shutil.copytree(bundle, staging / bundle.name, symlinks=True)
    os.symlink("/Applications", staging / "Applications")
    ws.artifacts.mkdir(parents=True, exist_ok=True)
    image = ws.artifacts / f"OpenPixStudio-{version}-macos-{platform.machine()}.dmg"
    image.unlink(missing_ok=True)
    run(["hdiutil", "create", "-volname", "OpenPix Studio", "-srcfolder", staging,
         "-ov", "-format", "UDZO", image], quiet=True)
    return image


def package_windows(ws, application, version):
    """Pasta pronta compactada: o instalador (tools/package-installer.ps1) é outro caminho."""
    ws.artifacts.mkdir(parents=True, exist_ok=True)
    base = ws.artifacts / f"OpenPixStudio-{version}-windows-{platform.machine().lower()}"
    return Path(shutil.make_archive(str(base), "zip", root_dir=application.parent,
                                    base_dir=application.name))


def command_package(ws, args):
    setup(ws, quiet=True)
    step("Dependências de empacotamento")
    install_requirements(ws, "requirements-build.txt")
    step("Ícone do aplicativo")
    icons, icon = build_icons(ws)
    step("Pacote do aplicativo")
    environment = {**os.environ, "OPENPIXSTUDIO_PROJECT_DIR": str(PROJECT),
                   "OPENPIXSTUDIO_BUILD_DIR": str(ws.build), "OPENPIXSTUDIO_ICON": str(icon)}
    run([ws.python, "-B", "-m", "PyInstaller", "--noconfirm", "--distpath", ws.desktop,
         "--workpath", ws.work / "package", TOOLS / "openpixstudio.spec"], env=environment)
    version = app_version()
    application = ws.desktop / "OpenPixStudio"
    if MACOS:
        bundle = ws.desktop / "OpenPixStudio.app"
        if not bundle.is_dir():
            fail("o PyInstaller não gerou OpenPixStudio.app.")
        print(f"Aplicativo: {bundle}")
        if not args.no_archive:
            print(f"Imagem de disco: {package_macos(ws, bundle, version)}")
    elif LINUX:
        print(f"Aplicativo: {application / 'OpenPixStudio'}")
        print(f"Linha de comando: {application / 'openpixstudio-cli'}")
        if not args.no_archive:
            print(f"Pacote: {package_linux(ws, application, icons, version)}")
    else:
        print(f"Aplicativo: {application / 'OpenPixStudio.exe'}")
        print(f"Linha de comando: {application / 'openpixstudio-cli.exe'}")
        if not args.no_archive:
            print(f"Pacote: {package_windows(ws, application, version)}")
    return 0


def command_installer(ws, args):
    """Instalador do Windows (registro, menu Iniciar e associação de .opx).

    Os outros sistemas usam o pacote nativo deles: `package` gera .dmg no macOS e
    .tar.gz com atalho .desktop no Linux.
    """
    if not WINDOWS:
        fail("o assistente de instalação é do Windows; use `package` no Linux e no macOS.")
    return subprocess.call(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass",
                            "-File", str(TOOLS / "package-installer.ps1"), *args.arguments],
                           cwd=str(PROJECT))


def changelog_section(version):
    """Trecho do CHANGELOG.md da versão pedida, sem o título da seção.

    O arquivo segue um formato simples: `## <versão> — <data>` abre a seção e o
    próximo `## ` a fecha. Uma versão sem seção é erro: uma release sem nota é
    uma página de download sem explicação.
    """
    path = PROJECT / "CHANGELOG.md"
    if not path.exists():
        fail("CHANGELOG.md não encontrado.")
    linhas = path.read_text(encoding="utf-8").splitlines()
    inicio = None
    for i, linha in enumerate(linhas):
        if linha.startswith("## ") and linha[3:].split("—")[0].strip() == version:
            inicio = i + 1
            break
    if inicio is None:
        fail(f"CHANGELOG.md não tem a seção da versão {version}.")
    fim = len(linhas)
    for i in range(inicio, len(linhas)):
        if linhas[i].startswith("## "):
            fim = i
            break
    return "\n".join(linhas[inicio:fim]).strip()


def command_notes(ws, args):
    """Notas da release: o trecho do CHANGELOG.md mais a tabela de download.

    É o que o .github/workflows/release.yml passa ao `gh release create`, e o que
    se lê na página da release. Rodar aqui mostra o texto antes de criar a tag.
    """
    version = args.version or app_version()
    partes = [f"OpenPix Studio {version} for Windows, macOS and Linux.", "",
              changelog_section(version), "",
              "## Download", "",
              "| System | File |",
              "| --- | --- |",
              f"| Windows | `OpenPixStudio-Setup-{version}.exe` (wizard), or the `.zip` |",
              "| macOS | the `.dmg`: drag the application to Applications |",
              "| Linux | the `.tar.gz`: `instalar.sh` copies it to `~/.local` |",
              "",
              "`SHA256SUMS.txt` carries the checksum of every file above.", ""]
    text = "\n".join(partes)
    if args.output:
        Path(args.output).write_text(text, encoding="utf-8")
        print(f"Notas em {args.output}")
    else:
        # Markdown com acentos e setas: o console do Windows não é UTF-8 por padrão.
        sys.stdout.buffer.write(text.encode("utf-8"))
        sys.stdout.buffer.flush()
    return 0


def command_docs(ws, args):
    """Site da documentação (MkDocs Material) em inglês, português e espanhol.

    As páginas ficam em `website/` e as imagens em `assets/`; o MkDocs precisa de
    tudo numa pasta só. O comando monta essa pasta na área externa, junto com uma
    cópia de `mkdocs.yml`, e gera o site a partir dela — nada gerado entra na
    árvore do projeto. Com `--serve`, a prévia local sobe em http://127.0.0.1:8000;
    ela é um retrato do que estava em `website/` na hora, então rode de novo depois
    de editar.
    """
    create_venv(ws)
    step("Dependências do site")
    install_requirements(ws, "requirements-docs.txt")
    step("Páginas")
    stage = ws.work / "docs-source"
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    shutil.copy2(PROJECT / "mkdocs.yml", stage / "mkdocs.yml")
    shutil.copytree(PROJECT / "website", stage / "docs")
    # Modelos que o mkdocs.yml aponta em theme.custom_dir (cabeça das páginas).
    shutil.copytree(PROJECT / "site-theme", stage / "site-theme")
    images = stage / "docs/img"
    images.mkdir(exist_ok=True)
    for image in sorted((PROJECT / "assets/readme").iterdir()):
        if image.is_file():
            shutil.copy2(image, images / image.name)
    for name in ("brand.svg", "brand-small.svg", "brand-16.svg"):
        brand = PROJECT / "assets" / name
        if brand.exists():
            shutil.copy2(brand, images / name)
    site = Path(args.output).resolve() if args.output else ws.artifacts / "site"
    if args.serve:
        return subprocess.call([str(ws.python), "-B", "-m", "mkdocs", "serve",
                                "-f", str(stage / "mkdocs.yml")], cwd=str(stage))
    step("Site")
    run([ws.python, "-B", "-m", "mkdocs", "build", "--strict",
         "-f", stage / "mkdocs.yml", "-d", site], cwd=stage)
    print(f"Site em {site}")
    return 0


COMMANDS = {
    "setup": (command_setup, "prepara o ambiente Python e compila o motor nativo"),
    "build": (command_build, "compila o motor (alvos do CMake)"),
    "run": (command_run, "abre o OpenPix Studio a partir das fontes"),
    "cli": (command_cli, "roda a linha de comando (ui.cli) a partir das fontes"),
    "check": (command_check, "fronteiras, build com avisos como erro e todos os testes"),
    "bench": (command_bench, "banco de medição do motor"),
    "package": (command_package, "gera o aplicativo e o pacote do sistema atual"),
    "installer": (command_installer, "instalador do Windows (só no Windows)"),
    "docs": (command_docs, "gera o site da documentação (--serve para a prévia)"),
    "paths": (command_paths, "mostra os caminhos da área externa"),
    "notes": (command_notes, "notas da release (CHANGELOG.md da versão)"),
}


def parser():
    root = argparse.ArgumentParser(prog="openpixstudio", description=__doc__,
                                   formatter_class=argparse.RawDescriptionHelpFormatter)
    subparsers = root.add_subparsers(dest="command", required=True)
    for name, (_, help_text) in COMMANDS.items():
        subparsers.add_parser(name, help=help_text)
    build = subparsers.choices["build"]
    build.add_argument("--target", action="append", help="alvo do CMake (repetível)")
    build.add_argument("--debug", action="store_true", help="build de depuração (invariantes)")
    build.add_argument("--werror", action="store_true", help="avisos como erro")
    for name in ("run", "cli", "installer"):
        subparsers.choices[name].add_argument(
            "arguments", nargs="*",
            help="repassados ao programa chamado, opções dele inclusive (`cli --help` é a ajuda dele)")
    subparsers.choices["run"].add_argument("--wait", action="store_true",
                                           help="espera a janela fechar (padrão: solta o processo)")
    bench = subparsers.choices["bench"]
    bench.add_argument("--sides", default="2048,4096,8192")
    bench.add_argument("--reps", type=int, default=7)
    subparsers.choices["package"].add_argument("--no-archive", action="store_true",
                                               help="só a pasta do aplicativo, sem .dmg/.tar.gz")
    docs = subparsers.choices["docs"]
    docs.add_argument("--serve", action="store_true", help="prévia local em vez de gerar o site")
    docs.add_argument("--output", help="pasta de saída (padrão: artifacts/site na área externa)")
    subparsers.choices["paths"].add_argument("--format", default="text",
                                             choices=("text", "powershell", "sh", "env", "json"))
    notes = subparsers.choices["notes"]
    notes.add_argument("--version", help="padrão: a APP_VERSION de ui/brand.py")
    notes.add_argument("--output", help="grava num arquivo em vez da saída padrão")
    return root


PASSTHROUGH = ("run", "cli", "installer")


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if argv and argv[0] in PASSTHROUGH:
        # Tudo depois do comando é do programa chamado: `cli --help` é a ajuda da
        # linha de comando do OpenPix Studio, não a deste condutor (`openpixstudio --help`).
        command, rest = argv[0], argv[1:]
        wait = command == "run" and rest[:1] == ["--wait"]
        args = argparse.Namespace(command=command, wait=wait, arguments=rest[1:] if wait else rest)
    else:
        args = parser().parse_args(argv)
    return COMMANDS[args.command][0](Workspace(), args)


if __name__ == "__main__":
    sys.exit(main())
