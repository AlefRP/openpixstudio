"""Textos do próprio Qt em português (botões padrão, diálogos prontos), para o editor e o instalador."""

from pathlib import Path
import sys

from PySide6.QtCore import QLibraryInfo, QTranslator


def install_translations(app):
    """Carrega qtbase_pt_BR: Salvar, Descartar, Cancelar etc.

    Procura onde o Qt instalado diz que as traduções estão e, num executável gerado
    pelo PyInstaller, junto dos arquivos do PySide6. Sem o arquivo, os textos do Qt
    ficam em inglês e nada mais muda. Devolve o tradutor instalado, ou None.
    """
    folders = [Path(QLibraryInfo.path(QLibraryInfo.LibraryPath.TranslationsPath))]
    bundle = getattr(sys, "_MEIPASS", None)
    if bundle:
        folders.append(Path(bundle) / "PySide6" / "translations")
    translator = QTranslator(app)
    for folder in folders:
        if translator.load("qtbase_pt_BR", str(folder)):
            app.installTranslator(translator)
            return translator
    return None
