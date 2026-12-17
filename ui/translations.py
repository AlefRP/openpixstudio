"""Idioma da interface: inglês (padrão), português e espanhol.

Os textos no código estão em português, que é a língua de origem: `tr()` troca
cada um pelo equivalente do catálogo escolhido (`ui/locale`). Em português o
catálogo é vazio e `tr()` devolve o próprio texto, então uma string esquecida
aparece em português no meio da interface em inglês — e o teste de cobertura
(`tests/test_i18n.py`) acusa isso antes do usuário ver.

Quem mostra texto chama `tr()` na hora de montar o widget e não guarda o
resultado: a escolha de idioma vale para a próxima janela, sem estado espalhado.
Também carrega os textos do próprio Qt (Salvar, Cancelar, Descartar) no idioma
atual.
"""

from pathlib import Path
import sys

from PySide6.QtCore import QLibraryInfo, QTranslator

from ui.locale import CATALOGS

SOURCE_LANGUAGE = "pt"  # a língua em que os literais estão escritos
DEFAULT_LANGUAGE = "en"
# Código, nome no próprio idioma e catálogo do Qt (None: o Qt já é inglês).
LANGUAGES = (
    ("en", "English", None),
    ("pt", "Português", "qtbase_pt_BR"),
    ("es", "Español", "qtbase_es"),
)
LANGUAGE_CODES = tuple(code for code, _name, _qt in LANGUAGES)

_language = DEFAULT_LANGUAGE
_catalog = CATALOGS[DEFAULT_LANGUAGE]
_requested = set()  # toda chave pedida nesta execução; só o teste de cobertura lê


def language():
    """Código do idioma em uso."""
    return _language


def language_name(code):
    """Nome do idioma no próprio idioma ("Português"), ou o código se for outro."""
    for item, name, _qt in LANGUAGES:
        if item == code:
            return name
    return code


def set_language(code):
    """Escolhe o idioma da interface. Devolve o código aplicado.

    Um código desconhecido (ou vazio) cai no padrão, para que uma preferência
    gravada por uma versão futura não impeça o programa de abrir.
    """
    global _language, _catalog
    _language = code if code in CATALOGS else DEFAULT_LANGUAGE
    _catalog = CATALOGS[_language]
    return _language


def system_language():
    """Idioma do sistema, se for um dos três; senão, o padrão."""
    from PySide6.QtCore import QLocale

    for code in QLocale().uiLanguages() + [QLocale().name()]:
        short = code.replace("_", "-").split("-")[0].lower()
        if short in CATALOGS:
            return short
    return DEFAULT_LANGUAGE


def tr(text):
    """O texto no idioma atual; o próprio texto quando não há tradução."""
    _requested.add(text)
    return _catalog.get(text, text)


def requested():
    """Chaves pedidas a `tr()` nesta execução (teste de cobertura)."""
    return frozenset(_requested)


def install_translations(app, code=None):
    """Define o idioma e carrega o catálogo do Qt (Salvar, Descartar, Cancelar).

    Procura onde o Qt instalado diz que as traduções estão e, num executável
    gerado pelo PyInstaller, junto dos arquivos do PySide6. Sem o arquivo, os
    textos do Qt ficam em inglês e nada mais muda. Devolve o tradutor
    instalado, ou None (inglês não precisa de um).
    """
    chosen = set_language(code or _language)
    catalog = next((qt for item, _name, qt in LANGUAGES if item == chosen), None)
    if not catalog:
        return None
    folders = [Path(QLibraryInfo.path(QLibraryInfo.LibraryPath.TranslationsPath))]
    bundle = getattr(sys, "_MEIPASS", None)
    if bundle:
        folders.append(Path(bundle) / "PySide6" / "translations")
    translator = QTranslator(app)
    for folder in folders:
        if translator.load(catalog, str(folder)):
            app.installTranslator(translator)
            return translator
    return None
