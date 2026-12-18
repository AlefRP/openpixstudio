"""Instalação e remoção do OpenPix Studio, sem janela (testável sem tocar no sistema).

Dois escopos, como os instaladores de editores modernos:

- todos os usuários: %ProgramFiles%\\OpenPix Studio, atalhos comuns (ProgramData e Área de
  trabalho pública) e registro em HKEY_LOCAL_MACHINE; exige administrador (UAC);
- só para mim: %LOCALAPPDATA%\\Programs\\OpenPix Studio e HKEY_CURRENT_USER, sem administrador.

Nos dois: entrada em "Aplicativos instalados" e, se pedido, a associação dos .opx. O
marcador da pasta guarda o escopo, e a remoção desfaz exatamente o que foi feito.

O que toca o sistema fica em `WindowsIntegration`; os testes usam uma integração
falsa. Instalar e remover são geradores de passos (feito, total, mensagem) para a
janela mostrar o progresso sem travar.
"""

import atexit
from dataclasses import dataclass, field
from datetime import date
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import zipfile
from ui.translations import tr

APP_NAME = "OpenPix Studio"
APP_KEY = "OpenPixStudio"  # chave de desinstalação e organização das preferências
EXE_NAME = "OpenPixStudio.exe"
UNINSTALLER_NAME = "Desinstalar OpenPix Studio.exe"
MARKER = "openpixstudio-install.json"
PROG_ID = "OpenPixStudio.Projeto"
PUBLISHER = "OpenPix Studio"


def program_files():
    return Path(os.environ.get("ProgramW6432") or os.environ.get("ProgramFiles") or r"C:\Program Files")


def default_install_dir(all_users=False):
    """Arquivos de Programas (todos os usuários) ou a pasta de programas do usuário."""
    if all_users:
        return program_files() / APP_NAME
    base = os.environ.get("LOCALAPPDATA") or str(Path.home() / "AppData" / "Local")
    return Path(base) / "Programs" / APP_NAME


def frozen_payload():
    """Pacote do aplicativo dentro do instalador gerado (PyInstaller), ou None."""
    bundle = getattr(sys, "_MEIPASS", None)
    path = Path(bundle) / "payload.zip" if bundle else None
    return path if path and path.exists() else None


def build_payload(source, output):
    """Compacta a pasta do aplicativo empacotado (onde está OpenPixStudio.exe) no pacote do instalador."""
    source, output = Path(source), Path(output)
    if not (source / EXE_NAME).exists():
        raise FileNotFoundError(f"{EXE_NAME} não está em {source}")
    output.parent.mkdir(parents=True, exist_ok=True)
    files = sorted(p for p in source.rglob("*") if p.is_file())
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for path in files:
            archive.write(path, path.relative_to(source).as_posix())
    return len(files)


@dataclass
class InstallOptions:
    target: Path
    start_menu: bool = True
    desktop: bool = True
    associate: bool = True
    system: bool = True  # False: só arquivos (testes e instalação portátil)
    all_users: bool = False  # True: Arquivos de Programas e HKEY_LOCAL_MACHINE (administrador)


@dataclass
class InstalledInfo:
    version: str = ""
    files: list = field(default_factory=list)
    shortcuts: list = field(default_factory=list)
    associated: bool = False
    all_users: bool = False


def read_marker(target):
    """O que uma instalação anterior gravou na pasta; None se não houver."""
    try:
        data = json.loads((Path(target) / MARKER).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    return InstalledInfo(str(data.get("version", "")), list(data.get("files", [])),
                         list(data.get("shortcuts", [])), bool(data.get("associated", False)),
                         bool(data.get("all_users", False)))  # marcadores antigos: só para o usuário


def find_installation(integration_factory=None):
    """Instalação existente, (pasta, para todos os usuários), pelo registro ou pelas pastas padrão."""
    factory = integration_factory or WindowsIntegration
    for all_users in (True, False):
        for folder in (factory(all_users).registered_location(), default_install_dir(all_users)):
            info = read_marker(folder) if folder else None
            if info:
                return Path(folder), info.all_users
    return None


def is_admin():
    """O processo tem direitos de administrador (no Windows, elevado pelo UAC)."""
    if sys.platform != "win32":
        return hasattr(os, "geteuid") and os.geteuid() == 0
    try:
        import ctypes
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except (AttributeError, OSError):
        return False


def relaunch_elevated(arguments):
    """Abre de novo este instalador como administrador (aviso do UAC). False se não abrir ou o usuário recusar."""
    if sys.platform != "win32":
        return False
    import ctypes
    if getattr(sys, "frozen", False):
        program, params, folder = sys.executable, subprocess.list2cmdline(arguments), None
    else:  # pelas fontes: python -m ui.installer, a partir da raiz do projeto
        program = sys.executable
        params = subprocess.list2cmdline(["-m", "ui.installer", *arguments])
        folder = str(Path(__file__).resolve().parents[2])
    shell_execute = ctypes.windll.shell32.ShellExecuteW
    shell_execute.restype = ctypes.c_ssize_t
    return shell_execute(None, "runas", program, params, folder, 1) > 32  # SW_SHOWNORMAL


class WindowsIntegration:
    """Atalhos e registro do Windows, do usuário ou da máquina. Fora do Windows, não faz nada."""

    UNINSTALL = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\\" + APP_KEY
    CLASSES = r"Software\Classes"
    EXTENSION = CLASSES + r"\.opx"

    def __init__(self, all_users=False):
        self.enabled = sys.platform == "win32"
        self.all_users = all_users

    # ---- pastas ----

    def start_menu_dir(self):
        if self.all_users:
            base = Path(os.environ.get("ProgramData", r"C:\ProgramData"))
        else:
            base = Path(os.environ.get("APPDATA", Path.home()))
        return base / "Microsoft" / "Windows" / tr("Start Menu") / "Programs"

    def desktop_dir(self):
        if self.all_users:
            return Path(os.environ.get("PUBLIC", r"C:\Users\Public")) / "Desktop"
        from PySide6.QtCore import QStandardPaths
        return Path(QStandardPaths.writableLocation(QStandardPaths.StandardLocation.DesktopLocation))

    # ---- atalhos ----

    def create_shortcut(self, link, target):
        """Atalho .lnk; o ícone vem do próprio executável."""
        if not self.enabled:
            return False
        from PySide6.QtCore import QFile
        link = Path(link)
        link.parent.mkdir(parents=True, exist_ok=True)
        if link.exists():
            link.unlink()
        return QFile.link(str(target), str(link))

    def remove_file(self, path):
        try:
            Path(path).unlink()
        except OSError:
            pass

    # ---- registro ----

    def _root(self):
        import winreg
        return winreg.HKEY_LOCAL_MACHINE if self.all_users else winreg.HKEY_CURRENT_USER

    def _set_values(self, path, values):
        import winreg
        with winreg.CreateKeyEx(self._root(), path, 0, winreg.KEY_WRITE) as key:
            for name, value in values.items():
                kind = winreg.REG_DWORD if isinstance(value, int) else winreg.REG_SZ
                winreg.SetValueEx(key, name, 0, kind, value)

    def _delete_tree(self, path, root=None):
        import winreg
        root = self._root() if root is None else root
        try:
            with winreg.OpenKey(root, path, 0, winreg.KEY_ALL_ACCESS) as key:
                while True:
                    try:
                        child = winreg.EnumKey(key, 0)
                    except OSError:
                        break
                    self._delete_tree(path + "\\" + child, root)
            winreg.DeleteKey(root, path)
        except FileNotFoundError:
            pass

    def _get(self, path, name=""):
        import winreg
        try:
            with winreg.OpenKey(self._root(), path) as key:
                return winreg.QueryValueEx(key, name)[0]
        except OSError:
            return None

    def registered_location(self):
        """Pasta da instalação registrada em "Aplicativos instalados" neste escopo, ou None."""
        if not self.enabled:
            return None
        value = self._get(self.UNINSTALL, "InstallLocation")
        return Path(value) if value else None

    def write_uninstall_entry(self, values):
        if self.enabled:
            self._set_values(self.UNINSTALL, values)

    def remove_uninstall_entry(self):
        if self.enabled:
            self._delete_tree(self.UNINSTALL)

    def associate(self, exe):
        """Projetos .opx abrem no OpenPix Studio (para este usuário ou para todos, conforme o escopo)."""
        if not self.enabled:
            return
        exe = str(exe)
        self._set_values(self.EXTENSION, {"": PROG_ID})
        self._set_values(self.EXTENSION + r"\OpenWithProgids", {PROG_ID: ""})
        self._set_values(self.CLASSES + "\\" + PROG_ID, {"": f"Projeto {APP_NAME}"})
        self._set_values(self.CLASSES + "\\" + PROG_ID + r"\DefaultIcon", {"": f'"{exe}",0'})
        self._set_values(self.CLASSES + "\\" + PROG_ID + r"\shell\open\command", {"": f'"{exe}" "%1"'})
        self._notify_associations()

    def unassociate(self):
        if not self.enabled:
            return
        if self._get(self.EXTENSION) == PROG_ID:  # só desfaz se ainda é nossa
            self._delete_tree(self.EXTENSION)
        self._delete_tree(self.CLASSES + "\\" + PROG_ID)
        self._notify_associations()

    def _notify_associations(self):
        try:
            import ctypes
            ctypes.windll.shell32.SHChangeNotify(0x08000000, 0, None, None)  # SHCNE_ASSOCCHANGED
        except (AttributeError, OSError):
            pass

    def remove_preferences(self):
        """Preferências da interface (tema, painéis, recentes) de quem está desinstalando."""
        if self.enabled:
            import winreg
            self._delete_tree(r"Software\OpenPixStudio", winreg.HKEY_CURRENT_USER)


def _safe_member(target, name):
    """Destino de um arquivo do pacote; recusa caminhos que saiam da pasta (zip-slip)."""
    parts = PurePosixPath(name).parts
    if not parts or name.startswith(("/", "\\")) or ".." in parts or ":" in parts[0]:
        raise ValueError(f"Caminho inválido no pacote: {name}")
    path = (target / Path(*parts)).resolve()
    if not path.is_relative_to(target.resolve()):
        raise ValueError(f"Caminho inválido no pacote: {name}")
    return path


def _remove_files(target, names):
    """Apaga os arquivos listados e as pastas que ficarem vazias; arquivos alheios ficam."""
    target = Path(target)
    folders = set()
    for name in names:
        path = target / name
        try:
            path.unlink()
        except FileNotFoundError:
            pass
        folders.update(parent for parent in path.parents if parent != target and parent.is_relative_to(target))
    for folder in sorted(folders, key=lambda p: len(p.parts), reverse=True):
        try:
            folder.rmdir()
        except OSError:
            pass


class Installation:
    def __init__(self, payload, options, version, integration=None, uninstaller=None):
        self.payload = Path(payload)
        self.options = options
        self.version = version
        self.integration = integration or WindowsIntegration(options.all_users)
        # Cópia do próprio instalador que vira o desinstalador (só no instalador gerado).
        self.uninstaller = Path(uninstaller) if uninstaller else None
        if self.uninstaller is None and getattr(sys, "frozen", False):
            self.uninstaller = Path(sys.executable)

    @property
    def exe(self):
        return Path(self.options.target) / EXE_NAME

    def steps(self):
        """Arquivos, desinstalador, atalhos, registro e marcador; um passo por arquivo."""
        target = Path(self.options.target)
        target.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(self.payload) as archive:
            members = [m for m in archive.infolist() if not m.is_dir()]
            total = len(members) + 3
            self._drop_stale(target, {m.filename for m in members})
            yield 0, total, tr("Preparando a pasta…")
            for index, member in enumerate(members, 1):
                self._extract(archive, member, target)
                yield index, total, member.filename
        files = [m.filename for m in members] + self._copy_uninstaller(target)
        yield total - 2, total, tr("Criando atalhos…")
        shortcuts = self._shortcuts() if self.options.system else []
        yield total - 1, total, tr("Registrando no Windows…")
        associated = self._register(target, files) if self.options.system else False
        marker = {"version": self.version, "files": files + [MARKER], "shortcuts": shortcuts,
                  "associated": associated, "all_users": self.options.all_users}
        (target / MARKER).write_text(json.dumps(marker, ensure_ascii=False, indent=1), encoding="utf-8")
        yield total, total, tr("Pronto")

    @staticmethod
    def _drop_stale(target, keep):
        """Atualização: sai o que a versão anterior instalou e esta não traz."""
        previous = read_marker(target)
        if previous:
            _remove_files(target, [f for f in previous.files if f not in keep])

    @staticmethod
    def _extract(archive, member, target):
        path = _safe_member(target, member.filename)
        path.parent.mkdir(parents=True, exist_ok=True)
        with archive.open(member) as source, open(path, "wb") as destination:
            shutil.copyfileobj(source, destination, 1 << 20)

    def _copy_uninstaller(self, target):
        if not (self.uninstaller and self.uninstaller.exists()):
            return []
        shutil.copy2(self.uninstaller, target / UNINSTALLER_NAME)
        return [UNINSTALLER_NAME]

    def _shortcuts(self):
        folders = []
        if self.options.start_menu:
            folders.append(self.integration.start_menu_dir())
        if self.options.desktop:
            folders.append(self.integration.desktop_dir())
        links = [Path(folder) / f"{APP_NAME}.lnk" for folder in folders]
        return [str(link) for link in links if self.integration.create_shortcut(link, self.exe)]

    def _register(self, target, files):
        """Entrada em "Aplicativos instalados" e, se pedido, a associação dos .opx."""
        self.integration.write_uninstall_entry(self.uninstall_entry(target, files))
        if not self.options.associate:
            return False
        self.integration.associate(self.exe)
        return True

    def uninstall_entry(self, target, files):
        size = sum((target / f).stat().st_size for f in files if (target / f).exists()) // 1024
        uninstaller = target / UNINSTALLER_NAME
        return {
            "DisplayName": APP_NAME,
            "DisplayVersion": self.version,
            "Publisher": PUBLISHER,
            "DisplayIcon": str(self.exe),
            "InstallLocation": str(target),
            "UninstallString": f'"{uninstaller}" --uninstall --target "{target}"',
            "QuietUninstallString": f'"{uninstaller}" --uninstall --silent --target "{target}"',
            "InstallDate": date.today().strftime("%Y%m%d"),
            "EstimatedSize": int(size),
            "NoModify": 1,
            "NoRepair": 1,
        }


class Uninstallation:
    def __init__(self, target, integration=None, remove_preferences=False):
        self.target = Path(target)
        self.integration = integration  # None: a do escopo gravado no marcador
        self.remove_preferences = remove_preferences

    def steps(self):
        info = read_marker(self.target)
        if info is None:
            raise FileNotFoundError(f"Não há instalação do {APP_NAME} em {self.target}")
        integration = self.integration or WindowsIntegration(info.all_users)
        total = len(info.files) + 2
        yield 0, total, tr("Removendo atalhos e registro…")
        for link in info.shortcuts:
            integration.remove_file(link)
        integration.remove_uninstall_entry()
        if info.associated:
            integration.unassociate()
        if self.remove_preferences:
            integration.remove_preferences()
        running = Path(sys.executable).resolve() if getattr(sys, "frozen", False) else None
        for index, name in enumerate(info.files, 1):
            path = self.target / name
            if running and path.resolve() == running:
                continue  # o desinstalador em execução é apagado depois que ele fechar
            _remove_files(self.target, [name])
            yield index, total, name
        if running and running.is_relative_to(self.target.resolve()):
            # Na saída do processo, não agora: a janela ainda fica aberta na página final.
            atexit.register(schedule_removal, running, self.target)
        else:
            try:
                self.target.rmdir()
            except OSError:
                pass  # sobrou algo do usuário: a pasta fica
        yield total, total, tr("Pronto")


def removal_command(executable, folder, attempts=60):
    """Linha do cmd que apaga o desinstalador assim que ele fechar (e a pasta, se ficar vazia).

    Tenta a cada ~1 s, até `attempts` vezes: o executável fica travado enquanto o processo
    (e, no PyInstaller, o processo que o extraiu) não termina. É uma string, não uma lista:
    com `/s /c "…"` o cmd tira só as aspas externas e mantém as internas; a lista do
    subprocess escaparia as internas como \\", que o cmd não entende.
    """
    # if/else com blocos: depois de um `if` falso o cmd ignora o resto da linha, inclusive um `& ping`.
    inner = (f'for /l %i in (1,1,{attempts}) do (del /f /q "{executable}" 2>nul & '
             f'if exist "{executable}" (ping 127.0.0.1 -n 2 >nul) else (rmdir "{folder}" 2>nul & exit))')
    return f'cmd.exe /d /s /c "{inner}"'


def schedule_removal(executable, folder):
    """Apaga o desinstalador (e a pasta, se vazia) logo depois de ele fechar."""
    if sys.platform != "win32":
        return
    subprocess.Popen(removal_command(executable, folder), creationflags=0x08000000, close_fds=True)  # sem janela


def launch(exe):
    """Abre o OpenPix Studio recém-instalado, independente do instalador."""
    if sys.platform == "win32" and is_admin():
        # Instalador elevado: pelo Explorer o programa abre como o usuário, sem herdar o administrador.
        subprocess.Popen(["explorer.exe", str(exe)], close_fds=True)
        return
    subprocess.Popen([str(exe)], cwd=str(Path(exe).parent), close_fds=True,
                     creationflags=0x00000008 if sys.platform == "win32" else 0)


def run_all(steps):
    """Consome um gerador de passos sem janela (modo silencioso); devolve o último passo."""
    from collections import deque
    last = deque(steps, maxlen=1)
    return last[0] if last else None
