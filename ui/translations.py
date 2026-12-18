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
import re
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

# Os especificadores que as mensagens do motor usam (editor.c: capture_parts).
_SPECIFIER = re.compile(r"%[-+ #0]*[0-9]*(?:\.[0-9]+)?[dsf]|%%")

# Nomes que o motor monta sozinho (px_document.c, editor_files.c), por ordem de
# tentativa: o sufixo de cópia é o último porque envolve os outros.
_GENERATED_NAMES = (
    (re.compile(r"Camada (?P<n>\d+)"), "Camada {n}"),
    (re.compile(r"Sem título-(?P<n>\d+)"), "Sem título-{n}"),
    (re.compile(r"(?P<nome>.+) cópia"), "{nome} cópia"),
)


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


def tr_name(name):
    """Traduz os nomes que o motor gera sozinho ("Fundo", "Camada 2").

    Nome de camada e de documento é conteúdo do projeto: fica no .opx e o
    usuário renomeia à vontade, então não passa por `tr()`. Mas os que o motor
    inventa saem em português e apareceriam assim na interface em inglês. Aqui
    só os padrões do motor são trocados, pelo texto todo ou pelo número; um
    nome escrito pelo usuário volta intacto, a não ser que ele o tenha
    escolhido igual a um desses — um preço pequeno diante de "Fundo" no painel
    de camadas de quem usa a interface em inglês.
    """
    if not name:
        return name
    for padrao, molde in _GENERATED_NAMES:
        match = padrao.fullmatch(name)
        if match:
            partes = {chave: (tr_name(valor) if chave == "nome" else valor)
                      for chave, valor in match.groupdict().items()}
            return tr(molde).format(**partes)
    return tr(name) if name in _catalog else name


def tr_message(text, fmt, args):
    """A mensagem do motor (barra de status, diálogo) no idioma da interface.

    O motor manda três coisas: o texto já montado, que é o que a linha de comando
    lê (`specs/20`), o formato — o texto como está escrito no C, que é a chave da
    tradução — e cada argumento já convertido, na ordem. Aqui o formato traduzido
    recebe os argumentos de volta, um por especificador.

    Qualquer desencontro devolve o texto montado: sem formato, com uma tradução
    que mudou a quantidade de especificadores, ou com um formato que o motor não
    soube separar. A mensagem pode sair na língua de origem, mas nunca some nem
    aparece pela metade. Os argumentos entram na ordem em que estão, então uma
    tradução não pode trocá-los de lugar — `tests/test_i18n.py` confere isso.
    """
    if not fmt:
        return text
    translated = tr(fmt)
    pieces, remaining, end = [], list(args), 0
    for match in _SPECIFIER.finditer(translated):
        pieces.append(translated[end:match.start()])
        if match.group() == "%%":
            pieces.append("%")
        elif remaining:
            pieces.append(remaining.pop(0))
        else:
            return text
        end = match.end()
    if remaining:
        return text
    pieces.append(translated[end:])
    return "".join(pieces)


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
