import argparse
import sys
import os
import ctypes
from pathlib import Path
from PySide6.QtCore import QObject, QSettings, QTimer, Signal
from PySide6.QtWidgets import QApplication, QMessageBox
from PySide6.QtGui import QFontDatabase, QFont
from ui import crashlog
from ui.brand import APP_ID, APP_NAME, APP_VERSION, SETTINGS_APP, SETTINGS_ORG, app_icon
from ui.translations import DEFAULT_LANGUAGE, LANGUAGE_CODES, install_translations, system_language
from ui.native import Engine, EngineLoadError
from ui.window import Window


class FailureNotice(QObject):
    """Aviso de erro interno na thread da interface: o gancho de exceção pode rodar em
    outra thread, e o sinal entrega na fila do Qt. O aplicativo continua aberto."""

    raised = Signal(str, str)

    def __init__(self, parent_widget=None):
        super().__init__()
        self.parent_widget = parent_widget
        self.box = None
        self.raised.connect(self._show)

    def notify(self, summary, path):
        self.raised.emit(summary, str(path) if path else "")

    def _show(self, summary, path):
        where = f"\n\nDetalhes gravados em:\n{path}" if path else ""
        self.box = QMessageBox(QMessageBox.Icon.Warning, APP_NAME,
                               "Ocorreu um erro interno. O OpenPix Studio continua aberto; "
                               f"salve seu trabalho com outro nome por segurança.{where}",
                               QMessageBox.StandardButton.Ok, self.parent_widget)
        self.box.setDetailedText(summary)
        self.box.open()  # sem bloquear: o próximo erro (no máximo um aviso a cada 30 s) não empilha laços


def _language(args):
    """Idioma da interface: --lang, a preferência gravada, ou o do sistema.

    Precisa valer antes da janela: menus, painéis e diálogos são montados uma
    vez. Com --fresh ou --capture fica no padrão, como no resto do programa:
    testes e capturas não podem depender do idioma da máquina.
    """
    if args.lang:
        return args.lang
    if args.fresh or args.capture:
        return DEFAULT_LANGUAGE
    saved = QSettings(SETTINGS_ORG, SETTINGS_APP).value("language", "", type=str)
    return saved or system_language()


def fatal(title, text, detail):
    """Falha antes da janela: diálogo bloqueante e código de saída 1."""
    box = QMessageBox(QMessageBox.Icon.Critical, title, text)
    if detail:
        box.setDetailedText(detail)
    box.exec()
    return 1


def main():
    crashlog.install(APP_VERSION)  # antes de tudo: falha na carga também fica registrada
    parser = argparse.ArgumentParser(
        description=f"{APP_NAME} · Qt 6 + motor de edição em C"
    )
    parser.add_argument("files", nargs="*")
    parser.add_argument("--capture")
    parser.add_argument("--size", default="1440x900")
    parser.add_argument("--light", action="store_true")
    parser.add_argument("--lang", choices=LANGUAGE_CODES,
                        help="idioma da interface nesta execução (Preferências › Interface)")
    parser.add_argument("--fresh", action="store_true")
    parser.add_argument("--control", action="store_true",
                        help="aceita openpixstudio-cli --bridge nesta execução (Preferências › Automação)")
    args = parser.parse_args()
    # QWidget::grab corrompe QOpenGLWidget com QPainter no Qt 6.12; a captura de
    # widgets usa o canvas CPU, salvo se o usuário escolheu outro modo.
    if args.capture and not os.environ.get("OPENPIXSTUDIO_CANVAS"):
        os.environ["OPENPIXSTUDIO_CANVAS"] = "software"
    if sys.platform == "win32":
        ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID(APP_ID)
    app = QApplication.instance() or QApplication(sys.argv[:1])  # testes já têm uma
    app.setStyle("Fusion")
    app.setApplicationName(APP_NAME)
    app.setOrganizationName(APP_NAME)
    app.setWindowIcon(app_icon())
    install_translations(app, _language(args))
    # The Windows offscreen plugin has no system font discovery. Load installed fonts for QA.
    if not QFontDatabase.families() and sys.platform == "win32":
        for face in ("segoeui.ttf", "seguisb.ttf", "segoeuib.ttf"):
            QFontDatabase.addApplicationFont(
                str(Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts" / face)
            )
    # Fonte base: a do sistema em cada plataforma. No Linux ela vem do fontconfig,
    # e fixar uma família aqui atropelaria o tema do usuário.
    if sys.platform == "win32":
        app.setFont(QFont("Segoe UI", 9))
    elif sys.platform == "darwin":
        app.setFont(QFont(".AppleSystemUIFont", 13))
    try:
        engine = Engine()
    except EngineLoadError as error:
        path = crashlog.write(crashlog.report(*sys.exc_info()))
        detail = error.detail + (f"\n\nRegistro: {path}" if path else "")
        return fatal(APP_NAME, str(error), detail)
    window = Window(engine, restore=not (args.fresh or args.capture))
    notice = FailureNotice(window)
    crashlog.install(APP_VERSION, notice.notify)
    if args.fresh or args.capture:
        w, h = map(int, args.size.split("x"))
        window.resize(w, h)
    if args.light:
        window.set_theme(True)
    window.show()
    if args.control:
        window.control.set_enabled(True)
    if args.files:
        QTimer.singleShot(0, lambda: window.open_files(args.files))
    if args.capture:

        def capture():
            window.refresh()
            Path(args.capture).parent.mkdir(parents=True, exist_ok=True)
            ok = window.grab().save(args.capture)
            print("Capture:", args.capture, ok, window.size().toTuple(), flush=True)
            app.exit(0 if ok else 1)

        QTimer.singleShot(800, capture)
    result = app.exec()
    engine.close()
    return result


if __name__ == "__main__":
    sys.exit(main())
