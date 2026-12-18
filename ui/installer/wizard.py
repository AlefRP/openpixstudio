"""Janela do instalador: mesma barra de título, tema e marca do OpenPix Studio.

Páginas: opções → progresso → pronto (instalar) e confirmação → progresso → pronto
(desinstalar). Se já houver uma instalação, a página de opções oferece Atualizar e
Desinstalar. O trabalho é feito pelos geradores de `system`, consumidos aos poucos
por um temporizador: a janela continua respondendo sem precisar de outra thread.

Instalar para todos os usuários (ou remover uma instalação assim) exige administrador:
a janela abre de novo o instalador pelo UAC com as mesmas escolhas e `--auto`, e a
cópia elevada começa direto pelo progresso.
"""

import argparse
import sys
import time
from pathlib import Path

from PySide6.QtCore import QCoreApplication, Qt, QTimer
from PySide6.QtGui import QColor, QPainter
from PySide6.QtWidgets import (
    QApplication, QCheckBox, QFileDialog, QHBoxLayout, QLabel, QLineEdit, QMessageBox, QProgressBar,
    QPushButton, QRadioButton, QStackedWidget, QVBoxLayout, QWidget,
)

from ui import brand
from ui.components.common import refresh_icons, tool_button
from ui.components.title_bar import NativeCaptionTheme, polish_native_frame
from ui.installer import system
from ui.style import theme
from ui.themes import tokens
from ui.translations import install_translations, system_language, tr

WIDTH, HEIGHT = 660, 500
NEEDS_ADMIN_INSTALL = ("Sem a permissão de administrador não dá para instalar para todos os usuários. "
                       "Escolha “Só para mim” para instalar sem ela.")
NEEDS_ADMIN_REMOVE = ("Sem a permissão de administrador não dá para remover uma instalação feita "
                      "para todos os usuários.")


def _inside_bundle(path):
    """O arquivo está na pasta temporária deste instalador (some quando ele fechar)."""
    bundle = getattr(sys, "_MEIPASS", None)
    return bool(bundle) and Path(path).resolve().is_relative_to(Path(bundle).resolve())


def windows_prefers_light():
    """Modo de aplicativo do Windows (Configurações › Personalização › Cores); escuro se não souber."""
    if sys.platform != "win32":
        return False
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,
                            r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize") as key:
            return bool(winreg.QueryValueEx(key, "AppsUseLightTheme")[0])
    except OSError:
        return False


def extra_style(light):
    """O que o instalador tem e o editor não: barra de progresso e títulos de seção."""
    t = tokens(light)
    return f"""
QProgressBar {{ background: {t.field}; border: 1px solid {t.control_border}; border-radius: 4px; height: 8px;
               color: transparent; }}
QProgressBar::chunk {{ background: {t.accent}; border-radius: 3px; }}
QLabel#section {{ color: {t.muted}; font-size: 10px; font-weight: 700; letter-spacing: 0.5px; }}
QLabel#lead {{ color: {t.muted}; font-size: 13px; }}
QLabel#headline {{ font-size: 26px; font-weight: 600; }}
QWidget#installerBody {{ background: {t.panel}; }}
QCheckBox {{ spacing: 8px; padding: 2px 0; }}
"""


class Header(QWidget):
    """Faixa do topo como a do editor: marca, título, tema e botões da janela; arrastar move."""

    def __init__(self, window, title, light):
        super().__init__(window)
        self.setObjectName("titleBar")
        self.setFixedHeight(38)
        row = QHBoxLayout(self)
        row.setContentsMargins(12, 0, 4, 0)
        row.setSpacing(8)
        logo = QLabel()
        logo.setPixmap(brand.render(18, logo.devicePixelRatioF()))
        row.addWidget(logo)
        self.title = QLabel(title)
        self.title.setObjectName("windowTitle")
        row.addWidget(self.title)
        row.addStretch()
        self.theme_button = tool_button("sun" if not light else "moon", tr("Alternar tema"), window.toggle_theme,
                                        light=light)
        self.minimize = tool_button("minus", "Minimizar", window.showMinimized, light=light)
        self.close_button = tool_button("x", tr("Fechar"), window.close, light=light)
        for button in (self.theme_button, self.minimize, self.close_button):
            button.setFixedSize(34, 30)
            row.addWidget(button)

    def mousePressEvent(self, event):
        handle = self.window().windowHandle()
        if event.button() == Qt.MouseButton.LeftButton and handle is not None:
            handle.startSystemMove()


def _label(text, name=None, wrap=False):
    label = QLabel(text)
    if name:
        label.setObjectName(name)
    label.setWordWrap(wrap)
    return label


class InstallerWindow(QWidget):
    def __init__(self, *, payload=None, target=None, uninstall=False, light=None, integration=None,
                 version=brand.APP_VERSION, all_users=None, auto=False, locate=None):
        super().__init__(None, Qt.WindowType.Window | Qt.WindowType.FramelessWindowHint)
        self.payload = Path(payload) if payload else system.frozen_payload()
        self.uninstalling = uninstall
        self.integration = integration
        self.version = version
        self.auto = auto  # cópia elevada pelo UAC: começa direto, sem pedir de novo
        self.light = windows_prefers_light() if light is None else light
        self.native_border = False
        self.busy = False
        self._steps = None
        self._after = None
        self._origin = None
        self._timer = QTimer(self)
        self._timer.timeout.connect(self._tick)
        self.options_page = self.confirm_page = None
        self.existing = self._existing(target, locate)
        if all_users is None:
            all_users = self.existing[1] if self.existing else True  # padrão: Arquivos de Programas
        if target:
            default = Path(target)
        elif self.existing:
            default = self.existing[0]
        else:
            default = system.default_install_dir(all_users)
        self.setWindowIcon(brand.app_icon())
        self.setFixedSize(WIDTH, HEIGHT)
        self.caption_theme = NativeCaptionTheme(lambda: self.light, self)
        QApplication.instance().installEventFilter(self.caption_theme)  # caixas de mensagem no mesmo tema

        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        self.header = Header(self, "", self.light)
        layout.addWidget(self.header)
        self.pages = QStackedWidget()
        self.pages.setObjectName("installerBody")
        layout.addWidget(self.pages, 1)
        if uninstall:
            self.confirm_page = self._uninstall_page(default)
            self.pages.addWidget(self.confirm_page)
        else:
            self.options_page = self._options_page(default, all_users)
            self.pages.addWidget(self.options_page)
        self.progress_page = self._progress_page()
        self.done_page = self._done_page()
        self.pages.addWidget(self.progress_page)
        self.pages.addWidget(self.done_page)
        self._set_title()
        self.apply_theme()
        if auto:
            QTimer.singleShot(0, self.start_uninstall if uninstall else self.start_install)

    @staticmethod
    def _existing(target, locate):
        """(pasta, para todos) de uma instalação já feita: na pasta dada ou a encontrada no sistema."""
        if target:
            info = system.read_marker(target)
            return (Path(target), info.all_users) if info else None
        return (locate or system.find_installation)()

    def _set_title(self):
        title = (tr("Desinstalar {app}") if self.uninstalling else tr("Instalar {app}")).format(
            app=brand.APP_NAME)
        self.setWindowTitle(title)
        self.header.title.setText(title)

    # ---- páginas ----

    def _footer(self, *buttons, left=()):
        footer = QWidget()
        footer.setObjectName("panelFooter")
        row = QHBoxLayout(footer)
        row.setContentsMargins(20, 12, 20, 12)
        for button in left:
            row.addWidget(button)
        row.addStretch()
        for button in buttons:
            row.addWidget(button)
        return footer

    def _page(self, body, footer):
        page = QWidget()
        column = QVBoxLayout(page)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(0)
        inner = QWidget()
        inner.setLayout(body)
        body.setContentsMargins(32, 26, 32, 18)
        column.addWidget(inner, 1)
        column.addWidget(footer)
        return page

    def _hero(self, title, subtitle):
        row = QHBoxLayout()
        row.setSpacing(20)
        logo = QLabel()
        logo.setPixmap(brand.render(76, logo.devicePixelRatioF()))
        logo.setFixedSize(84, 84)
        logo.setAlignment(Qt.AlignmentFlag.AlignCenter)
        row.addWidget(logo, 0, Qt.AlignmentFlag.AlignTop)
        text = QVBoxLayout()
        text.setSpacing(4)
        headline, lead = _label(title, "headline"), _label(subtitle, "lead", wrap=True)
        text.addWidget(headline)
        text.addWidget(lead)
        text.addStretch()
        row.addLayout(text, 1)
        return row, lead

    def _options_page(self, default, all_users):
        body = QVBoxLayout()
        body.setSpacing(10)
        subtitle = tr("Versão {v}. Editor de imagens com camadas, máscaras, ajustes e filtros.").format(v=self.version)
        body.addLayout(self._hero(brand.APP_NAME, subtitle)[0])
        body.addSpacing(6)
        body.addWidget(_label(tr("INSTALAR PARA"), "section"))
        scope = QHBoxLayout()
        scope.setSpacing(28)
        self.scope_all = QRadioButton(tr("Todos os usuários (Arquivos de Programas)"))
        self.scope_all.setToolTip(tr("Pede permissão de administrador"))
        self.scope_me = QRadioButton(tr("Só para mim"))
        self.scope_me.setToolTip(tr("Sem administrador, na pasta de programas do seu usuário"))
        (self.scope_all if all_users else self.scope_me).setChecked(True)
        scope.addWidget(self.scope_all)
        scope.addWidget(self.scope_me)
        scope.addStretch()
        body.addLayout(scope)
        body.addSpacing(4)
        body.addWidget(_label(tr("PASTA DE INSTALAÇÃO"), "section"))
        row = QHBoxLayout()
        self.target_edit = QLineEdit(str(default))
        self.target_edit.setMinimumHeight(30)
        browse = QPushButton(tr("Alterar…"))
        browse.clicked.connect(self._browse)
        row.addWidget(self.target_edit, 1)
        row.addWidget(browse)
        body.addLayout(row)
        self.start_menu = QCheckBox(tr("Atalho no menu Iniciar"))
        self.desktop = QCheckBox(tr("Atalho na área de trabalho"))
        self.associate = QCheckBox(tr("Abrir projetos .opx com o OpenPix Studio"))
        for box in (self.start_menu, self.desktop, self.associate):
            box.setChecked(True)
            body.addWidget(box)
        self.note = _label("", "muted", wrap=True)
        body.addWidget(self.note)
        body.addStretch()
        self.install_button = QPushButton(tr("Instalar"))
        self.install_button.setObjectName("primary")
        self.install_button.setMinimumWidth(110)
        self.install_button.clicked.connect(self.start_install)
        cancel = QPushButton(tr("Cancelar"))
        cancel.clicked.connect(self.close)
        left = []
        if self.existing:
            self.remove_button = QPushButton(tr("Desinstalar…"))
            self.remove_button.setToolTip(f"Remover o {brand.APP_NAME} de {self.existing[0]}")
            self.remove_button.clicked.connect(self.show_uninstall)
            left.append(self.remove_button)
        page = self._page(body, self._footer(cancel, self.install_button, left=left))
        self.scope_all.toggled.connect(self._scope_changed)
        self.target_edit.textChanged.connect(self._refresh_options)
        self._refresh_options()
        return page

    def _uninstall_page(self, target, back=False):
        body = QVBoxLayout()
        body.setSpacing(12)
        self.uninstall_target = Path(target)
        info = system.read_marker(target)
        version = f" {info.version}" if info and info.version else ""
        body.addLayout(self._hero(tr("Desinstalar o {app}").format(app=brand.APP_NAME),
                                  tr("O {app}{versao} será removido de {pasta}. "
                                     "Seus projetos (.opx) e imagens não são apagados.").format(
                                      app=brand.APP_NAME, versao=version, pasta=target))[0])
        body.addSpacing(8)
        self.remove_preferences = QCheckBox(tr("Apagar também as preferências (tema, painéis e arquivos recentes)"))
        body.addWidget(self.remove_preferences)
        if info and info.all_users:
            body.addWidget(_label(tr("Instalação para todos os usuários: o Windows pedirá permissão de administrador."),
                                  "muted", wrap=True))
        body.addStretch()
        self.uninstall_button = QPushButton(tr("Desinstalar"))
        self.uninstall_button.setObjectName("primary")
        self.uninstall_button.setMinimumWidth(110)
        self.uninstall_button.clicked.connect(self.start_uninstall)
        cancel = QPushButton("Voltar" if back else tr("Cancelar"))
        cancel.clicked.connect(self.back_to_options if back else self.close)
        return self._page(body, self._footer(cancel, self.uninstall_button))

    def _progress_page(self):
        body = QVBoxLayout()
        body.setSpacing(12)
        body.addStretch()
        self.progress_title = _label("Instalando…", "headline")
        body.addWidget(self.progress_title)
        self.progress = QProgressBar()
        self.progress.setTextVisible(False)
        self.progress.setFixedHeight(8)
        body.addWidget(self.progress)
        self.progress_label = _label("", "muted")
        self.progress_label.setTextFormat(Qt.TextFormat.PlainText)
        body.addWidget(self.progress_label)
        body.addStretch()
        footer = self._footer(_label(tr("Não feche esta janela."), "muted"))
        return self._page(body, footer)

    def _done_page(self):
        body = QVBoxLayout()
        body.setSpacing(10)
        hero, self.done_lead = self._hero(tr("Tudo pronto"), "")
        body.addLayout(hero)
        body.addSpacing(8)
        self.open_now = QCheckBox(f"Abrir o {brand.APP_NAME} agora")
        self.open_now.setChecked(True)
        body.addWidget(self.open_now)
        body.addStretch()
        finish = QPushButton(tr("Concluir"))
        finish.setObjectName("primary")
        finish.setMinimumWidth(110)
        finish.clicked.connect(self.finish)
        return self._page(body, self._footer(finish))

    # ---- opções ----

    def _payload_size(self):
        if not self.payload or not self.payload.exists():
            return 0
        import zipfile
        with zipfile.ZipFile(self.payload) as archive:
            return sum(item.file_size for item in archive.infolist())

    def _browse(self):
        folder = QFileDialog.getExistingDirectory(self, tr("Pasta de instalação"), self.target_edit.text())
        if folder:
            chosen = Path(folder)
            if chosen.name != brand.APP_NAME and not system.read_marker(chosen):
                chosen = chosen / brand.APP_NAME  # nunca espalha arquivos numa pasta que já tem outras coisas
            self.target_edit.setText(str(chosen))

    def target(self):
        return Path(self.target_edit.text().strip())

    def all_users(self):
        return self.scope_all.isChecked()

    def _scope_changed(self):
        """Trocar o escopo troca a pasta padrão, se o usuário não escolheu outra."""
        if self.target() == system.default_install_dir(not self.all_users()):
            self.target_edit.setText(str(system.default_install_dir(self.all_users())))
        self._refresh_options()

    def _refresh_options(self):
        target = self.target()
        previous = system.read_marker(target) if target.is_absolute() else None
        self.install_button.setText(tr("Atualizar") if previous else tr("Instalar"))
        if self.all_users():
            note = tr("Para todos os usuários; o Windows pedirá permissão de administrador.")
        else:
            note = tr("Só para você, sem pedir permissão de administrador.")
        size = self._payload_size()
        if size:
            note += " " + tr("Espaço necessário: {mb} MB.").format(mb=f"{size / 1e6:.0f}")
        if previous:
            note = tr("A versão {v} instalada nesta pasta será atualizada.").format(
                v=previous.version or tr("anterior")) + " " + note
        elif self.existing:  # outra pasta ou outro escopo: ficariam duas instalações
            note = (f"Já há um {brand.APP_NAME} em {self.existing[0]}; “Desinstalar…” remove aquele. " + note)
        self.note.setText(note)

    # ---- ações ----

    def _needs_elevation(self, all_users):
        """Escopo de máquina sem administrador. Com integração de teste, nunca."""
        return bool(all_users) and self.integration is None and sys.platform == "win32" and not system.is_admin()

    def _theme_argument(self):
        return "--light" if self.light else "--dark"

    def _elevate(self, arguments, refused):
        """Abre a cópia elevada e fecha esta; se o UAC for recusado, explica e fica."""
        if not self.auto and system.relaunch_elevated(arguments):
            self.close()
            return True
        QMessageBox.warning(self, brand.APP_NAME, refused)
        return False

    def _install_arguments(self, options):
        arguments = ["--target", str(options.target), "--all-users", "--auto", self._theme_argument()]
        arguments += [flag for flag, chosen in (("--no-start-menu", options.start_menu),
                                                ("--no-desktop", options.desktop),
                                                ("--no-association", options.associate)) if not chosen]
        if self.payload and not _inside_bundle(self.payload):
            arguments += ["--payload", str(self.payload)]  # o pacote embutido a cópia elevada já traz
        return arguments

    def start_install(self):
        target = self.target()
        if not target.is_absolute():
            QMessageBox.warning(self, brand.APP_NAME, tr("Escolha uma pasta completa, como C:\\Programas\\OpenPix Studio."))
            return
        if not self.payload or not self.payload.exists():
            QMessageBox.critical(self, brand.APP_NAME, tr("O pacote do programa não foi encontrado neste instalador."))
            return
        options = system.InstallOptions(target, self.start_menu.isChecked(), self.desktop.isChecked(),
                                        self.associate.isChecked(), all_users=self.all_users())
        if self._needs_elevation(options.all_users):
            self._elevate(self._install_arguments(options), NEEDS_ADMIN_INSTALL)
            return
        self.installation = system.Installation(self.payload, options, self.version, self.integration)
        self.progress_title.setText(f"Instalando o {brand.APP_NAME}…")
        self._run(self.installation.steps(), self._installed)

    def show_uninstall(self):
        """Da página de opções para a confirmação de remover a instalação encontrada."""
        if self.confirm_page is None:
            self.confirm_page = self._uninstall_page(self.existing[0], back=True)
            self.pages.addWidget(self.confirm_page)
            refresh_icons(self.confirm_page, self.light)
        self.uninstalling = True
        self._set_title()
        self.pages.setCurrentWidget(self.confirm_page)

    def back_to_options(self):
        self.uninstalling = False
        self._set_title()
        self.pages.setCurrentWidget(self.options_page)

    def start_uninstall(self):
        info = system.read_marker(self.uninstall_target)
        if info and self._needs_elevation(info.all_users):
            arguments = ["--uninstall", "--target", str(self.uninstall_target), "--auto", self._theme_argument()]
            if self.remove_preferences.isChecked():
                arguments.append("--remove-preferences")
            self._elevate(arguments, NEEDS_ADMIN_REMOVE)
            return
        uninstall = system.Uninstallation(self.uninstall_target, self.integration,
                                          self.remove_preferences.isChecked())
        self.progress_title.setText(f"Removendo o {brand.APP_NAME}…")
        self.open_now.hide()
        self._run(uninstall.steps(), self._uninstalled)

    def _run(self, steps, after):
        self.busy = True
        self.header.close_button.setEnabled(False)
        self._steps, self._after = steps, after
        self._origin = self.pages.currentWidget()
        self.pages.setCurrentWidget(self.progress_page)
        self._timer.start(0)

    def _tick(self):
        deadline = time.monotonic() + 0.03  # trabalha em fatias e devolve a vez à janela
        try:
            while time.monotonic() < deadline:
                done, total, message = next(self._steps)
                self.progress.setMaximum(max(total, 1))
                self.progress.setValue(done)
                self.progress_label.setText(message)
        except StopIteration:
            self._finish_run(None)
        except Exception as error:  # noqa: BLE001 — qualquer falha vira mensagem e volta à página anterior
            self._finish_run(error)

    def _finish_run(self, error):
        self._timer.stop()
        self.busy = False
        self.header.close_button.setEnabled(True)
        if error is None:
            self._after()
            return
        QMessageBox.critical(self, brand.APP_NAME, self._failure_text(error))
        self.pages.setCurrentWidget(self._origin)

    def _failure_text(self, error):
        if isinstance(error, PermissionError) and getattr(error, "winerror", None) == 32:  # em uso
            return (tr("Um arquivo está em uso. Feche o {app} e tente de novo.").format(app=brand.APP_NAME)
                    + f"\n\n{error}")
        if isinstance(error, PermissionError):
            hint = (tr("Para instalar em Arquivos de Programas, escolha “Todos os usuários”; ou escolha outra pasta.")
                    if not self.uninstalling
                    else tr("Feche o {app} e tente de novo.").format(app=brand.APP_NAME))
            return tr("Sem permissão para alterar esta pasta. {dica}").format(dica=hint) + f"\n\n{error}"
        return tr("Não foi possível concluir.") + f"\n\n{error}"

    def _installed(self):
        options = self.installation.options
        extras = []
        if options.system and options.start_menu:
            extras.append(tr("está no menu Iniciar"))
        if options.system and options.desktop:
            extras.append(tr("tem um atalho na área de trabalho"))
        if options.system and options.associate:
            extras.append(tr("abre projetos .opx com dois cliques"))
        modelo = (tr("O {app} foi instalado para todos os usuários em {pasta}.") if options.all_users
                  else tr("O {app} foi instalado em {pasta}."))
        text = modelo.format(app=brand.APP_NAME, pasta=self.target())
        if len(extras) > 1:
            lista = tr("{itens} e {ultimo}").format(itens=", ".join(extras[:-1]), ultimo=extras[-1])
            text += " " + tr("Ele {lista}.").format(lista=lista)
        elif extras:
            text += " " + tr("Ele {lista}.").format(lista=extras[0])
        self.headline_done(text)

    def _uninstalled(self):
        self.headline_done(tr("O {app} foi removido deste computador.").format(app=brand.APP_NAME))

    def headline_done(self, text):
        self.done_lead.setText(text)
        self.pages.setCurrentWidget(self.done_page)

    def finish(self):
        if not self.uninstalling and self.open_now.isChecked():
            exe = self.target() / system.EXE_NAME
            if exe.exists():
                system.launch(exe)
        self.close()

    # ---- tema e janela ----

    def toggle_theme(self):
        self.light = not self.light
        self.apply_theme()

    def apply_theme(self):
        app = QApplication.instance()
        theme(app, self.light)
        app.setStyleSheet(app.styleSheet() + extra_style(self.light))
        refresh_icons(self, self.light)
        self.header.theme_button.setProperty("iconName", "moon" if self.light else "sun")
        refresh_icons(self.header, self.light)
        if self.isVisible():
            self._polish_frame()
        self.update()

    def _polish_frame(self):
        self.native_border = polish_native_frame(self, tokens(self.light).control_border)
        margin = 0 if self.native_border else 1
        self.setContentsMargins(margin, margin, margin, margin)

    def showEvent(self, event):
        super().showEvent(event)
        self._polish_frame()

    def paintEvent(self, event):
        super().paintEvent(event)
        if not self.native_border:  # Windows 10 e outros sistemas: a janela desenha a própria borda
            painter = QPainter(self)
            painter.setPen(QColor(tokens(self.light).control_border))
            painter.drawRect(self.rect().adjusted(0, 0, -1, -1))

    def closeEvent(self, event):
        if self.busy:
            event.ignore()
            return
        super().closeEvent(event)


def _require_admin(all_users, args):
    if all_users and not args.no_system and sys.platform == "win32" and not system.is_admin():
        raise PermissionError(tr("para todos os usuários, execute como administrador."))


def _silent_uninstall(args):
    if args.target:
        target = Path(args.target)
    else:
        found = system.find_installation()
        target = found[0] if found else system.default_install_dir()
    info = system.read_marker(target)
    _require_admin(bool(info and info.all_users), args)
    integration = _NoSystem() if args.no_system else None  # None: a do escopo gravado
    system.run_all(system.Uninstallation(target, integration, args.remove_preferences).steps())


def _silent_install(args):
    payload = Path(args.payload) if args.payload else system.frozen_payload()
    if not payload:
        raise FileNotFoundError(tr("Pacote do programa não encontrado."))
    _require_admin(args.all_users, args)
    target = Path(args.target) if args.target else system.default_install_dir(args.all_users)
    options = system.InstallOptions(target, not args.no_start_menu, not args.no_desktop, not args.no_association,
                                    system=not args.no_system, all_users=args.all_users)
    system.run_all(system.Installation(payload, options, brand.APP_VERSION).steps())


def _silent(args):
    """Sem janela: instala ou remove com as opções da linha de comando. Código 0 = sucesso.

    Sem --all-users instala só para o usuário; a remoção segue o escopo gravado na pasta.
    """
    QCoreApplication.instance() or QCoreApplication(sys.argv[:1])
    try:
        (_silent_uninstall if args.uninstall else _silent_install)(args)
    except Exception as error:  # noqa: BLE001
        print(f"{brand.APP_NAME}: {error}", file=sys.stderr)
        return 1
    return 0


class _NoSystem(system.WindowsIntegration):
    """Remoção sem tocar em atalhos nem registro (pasta portátil ou testes)."""

    def __init__(self):
        super().__init__()
        self.enabled = False


def main(argv=None):
    parser = argparse.ArgumentParser(description=f"Instalador do {brand.APP_NAME} {brand.APP_VERSION}")
    parser.add_argument("--payload", help=tr("pacote .zip do programa (o instalador gerado já traz o seu)"))
    parser.add_argument("--target", help=tr("pasta de instalação"))
    parser.add_argument("--uninstall", action="store_true")
    parser.add_argument("--silent", action="store_true", help="sem janela")
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument("--all-users", action="store_true",
                       help=tr("Arquivos de Programas e registro da máquina (administrador)"))
    scope.add_argument("--just-me", action="store_true", help=tr("só para o usuário, sem administrador"))
    parser.add_argument("--auto", action="store_true", help=tr("com janela, começa sem esperar o clique"))
    parser.add_argument("--no-start-menu", action="store_true")
    parser.add_argument("--no-desktop", action="store_true")
    parser.add_argument("--no-association", action="store_true")
    parser.add_argument("--no-system", action="store_true", help=tr("só arquivos: sem atalhos nem registro"))
    parser.add_argument("--remove-preferences", action="store_true")
    parser.add_argument("--light", action="store_true")
    parser.add_argument("--dark", action="store_true")
    parser.add_argument("--make-payload", metavar="PASTA", help="gera o pacote a partir da pasta empacotada")
    parser.add_argument("--output", help=tr("arquivo .zip de --make-payload"))
    args = parser.parse_args(argv)
    if args.make_payload:
        count = system.build_payload(args.make_payload, args.output)
        print(f"Pacote: {count} arquivos em {args.output}")
        return 0
    if args.silent:
        return _silent(args)
    app = QApplication.instance() or QApplication(sys.argv[:1])
    app.setStyle("Fusion")
    app.setApplicationName(brand.APP_NAME)
    app.setWindowIcon(brand.app_icon())
    # O assistente roda antes de haver preferências: segue o idioma do sistema.
    install_translations(app, system_language())
    window = InstallerWindow(payload=args.payload, target=args.target, uninstall=args.uninstall,
                             light=_choice(args.light, args.dark),  # None: segue o tema do Windows
                             all_users=_choice(args.all_users, args.just_me),  # None: o escopo já instalado
                             auto=args.auto, integration=_NoSystem() if args.no_system else None)
    _apply_flags(window, args)
    window.show()
    return app.exec()


def _choice(yes, no):
    """Par de opções da linha de comando: True, False ou None (nenhuma das duas)."""
    if yes:
        return True
    return False if no else None


def _apply_flags(window, args):
    """Escolhas da linha de comando (as da cópia elevada) nos controles da janela."""
    if args.uninstall:
        window.remove_preferences.setChecked(args.remove_preferences)
        return
    for box, off in ((window.start_menu, args.no_start_menu), (window.desktop, args.no_desktop),
                     (window.associate, args.no_association)):
        box.setChecked(not off)
