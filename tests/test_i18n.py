"""Cobertura dos catálogos de idioma: nada da interface sobra em português.

Os literais do código estão em português (a língua de origem) e `tr()` os troca
pelo catálogo escolhido. Um literal esquecido, ou uma chave que mudou de texto
sem mudar no catálogo, aparece em português no meio da interface em inglês.

São três cercas: os catálogos entre si (mesmas chaves, mesmos {campos}); toda
chave escrita como `tr("texto")` no código, por varredura, mesmo em caminho que
nenhum teste percorre; e a janela montada em inglês, com os menus e as opções de
cada ferramenta, conferindo que nada visível ficou na língua de origem. O
assistente de instalação e a escolha de idioma têm cada um o seu teste.
"""

import ast
import os
import re
import sys
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from PySide6.QtWidgets import QApplication
from ui.locale import CATALOGS
from ui.native import TOOLS, Engine
from ui.translations import (
    DEFAULT_LANGUAGE,
    LANGUAGES,
    SOURCE_LANGUAGE,
    requested,
    set_language,
    tr_message,
)

APP = QApplication.instance() or QApplication([])
CAMPOS = re.compile(r"\{(\w+)")  # os nomes que .format() vai preencher
# Os especificadores das mensagens do motor (src/editor/editor.c: capture_parts).
ESPECIFICADORES = re.compile(r"%[-+ #0]*[0-9]*(?:\.[0-9]+)?[dsf]|%%")


class Catalogs(unittest.TestCase):
    """Os catálogos entre si, sem abrir janela."""

    def test_languages_have_catalogs(self):
        for code, _name, _qt in LANGUAGES:
            self.assertIn(code, CATALOGS, f"{code} não tem catálogo")
        self.assertEqual(CATALOGS[SOURCE_LANGUAGE], {},
                         "o catálogo da língua de origem é vazio por definição")

    def test_same_keys_in_every_language(self):
        chaves = {code: set(CATALOGS[code]) for code, _n, _q in LANGUAGES if CATALOGS[code]}
        referencia = chaves[DEFAULT_LANGUAGE]
        for code, conjunto in chaves.items():
            self.assertEqual(sorted(conjunto - referencia), [], f"{code} tem chaves a mais")
            self.assertEqual(sorted(referencia - conjunto), [], f"{code} tem chaves a menos")

    def test_translations_keep_the_placeholders(self):
        """Um {nome} perdido na tradução vira KeyError no .format() do usuário."""
        for code, _name, _qt in LANGUAGES:
            for chave, texto in CATALOGS[code].items():
                with self.subTest(idioma=code, chave=chave):
                    self.assertEqual(set(CAMPOS.findall(chave)), set(CAMPOS.findall(texto)))

    def test_translations_keep_the_format_specifiers(self):
        """Nas mensagens do motor, cada %s/%d recebe um argumento pela ordem.

        `tr_message` põe os argumentos na ordem em que estão, então a tradução
        precisa ter os mesmos especificadores, nos mesmos lugares: um a menos
        deixa um argumento sobrando e um a mais pede um que não existe — nos dois
        casos a mensagem volta à língua de origem em vez de sair errada.
        """
        for code, _name, _qt in LANGUAGES:
            for chave, texto in CATALOGS[code].items():
                with self.subTest(idioma=code, chave=chave):
                    self.assertEqual(ESPECIFICADORES.findall(chave), ESPECIFICADORES.findall(texto))

    def test_no_empty_translation(self):
        for code, _name, _qt in LANGUAGES:
            for chave, texto in CATALOGS[code].items():
                self.assertTrue(texto.strip(), f"{code}: “{chave}” ficou vazia")


class Literals(unittest.TestCase):
    """Todo tr("texto") escrito no código tem tradução nos dois idiomas.

    Não depende de abrir janela: pega uma chave nova no mesmo dia em que ela é
    escrita, mesmo num caminho que nenhum teste percorre.
    """

    def test_every_literal_key_is_translated(self):
        import ast
        chaves = {}
        for arquivo in sorted((ROOT / "ui").rglob("*.py")):
            if arquivo.name == "translations.py":
                continue
            arvore = ast.parse(arquivo.read_text(encoding="utf-8"))
            for no in ast.walk(arvore):
                if (isinstance(no, ast.Call) and isinstance(no.func, ast.Name) and no.func.id == "tr"
                        and no.args and isinstance(no.args[0], ast.Constant)
                        and isinstance(no.args[0].value, str)):
                    chaves.setdefault(no.args[0].value, f"{arquivo.name}:{no.lineno}")
        self.assertTrue(chaves, "nenhum tr() literal encontrado: a varredura quebrou")
        for code, _name, _qt in LANGUAGES:
            if code == SOURCE_LANGUAGE:
                continue
            faltando = sorted((texto, onde) for texto, onde in chaves.items() if texto not in CATALOGS[code])
            self.assertEqual(faltando, [], f"{code}: {len(faltando)} chaves literais sem tradução")


class Coverage(unittest.TestCase):
    """A interface em inglês, montada de verdade: toda chave pedida traduzida."""

    @classmethod
    def setUpClass(cls):
        set_language(DEFAULT_LANGUAGE)
        from ui.window import Window
        # Só o que ESTA janela pede: num `discover` os outros testes já pediram
        # chaves, inclusive nomes de camada que eles inventaram.
        cls.before = set(requested())
        cls.engine = Engine()
        cls.window = Window(cls.engine, restore=False)
        cls.window.show()
        APP.processEvents()
        cls.engine.call("new", 64, 48, 0)
        cls.window.refresh()
        APP.processEvents()
        cls._exercise(cls.window)

    @classmethod
    def tearDownClass(cls):
        cls.window.hide()
        cls.window.deleteLater()
        APP.processEvents()
        cls.engine.close()
        set_language(SOURCE_LANGUAGE)  # os outros testes conferem os rótulos do código

    @staticmethod
    def _exercise(window):
        """Abre o que só monta texto quando pedido: menus, dicas e painéis."""
        for menu in window.editor_menu.menus.values():
            menu.aboutToShow.emit()
        for tool in range(len(TOOLS)):
            window.choose_tool(tool)
            APP.processEvents()
        window.choose_tool(7)
        APP.processEvents()

    def test_every_requested_key_is_translated(self):
        pedidas = requested() - self.before
        self.assertTrue(pedidas, "a janela não pediu nenhuma chave: o teste não provaria nada")
        for code, _name, _qt in LANGUAGES:
            if code == SOURCE_LANGUAGE:
                continue
            faltando = sorted(pedidas - set(CATALOGS[code]))
            self.assertEqual(faltando, [], f"{code}: {len(faltando)} chaves sem tradução")

    def test_nothing_visible_stays_in_the_source_language(self):
        """Texto na tela igual a uma chave do catálogo é texto não traduzido."""
        from PySide6.QtWidgets import QWidget
        catalogo = CATALOGS[DEFAULT_LANGUAGE]
        sobrando = set()
        for widget in self.window.findChildren(QWidget):
            for metodo in ("text", "windowTitle", "toolTip", "placeholderText"):
                ler = getattr(widget, metodo, None)
                if not callable(ler):
                    continue
                try:
                    valor = ler()
                except TypeError:
                    continue
                # Uma tradução pode ser igual ao original ("Zoom", "OK"): só
                # acusa quando o inglês foi escrito diferente do português.
                if isinstance(valor, str) and valor in catalogo and catalogo[valor] != valor:
                    sobrando.add(valor)
        self.assertEqual(sorted(sobrando), [], "texto em português na interface em inglês")


class Preference(unittest.TestCase):
    """A escolha de idioma nas Preferências (ui/dialogs/preferences.py)."""

    def test_dialog_offers_the_languages_and_reports_the_choice(self):
        set_language(DEFAULT_LANGUAGE)
        from ui.dialogs.preferences import PreferencesDialog
        values = {"language": DEFAULT_LANGUAGE, "theme_mode": "dark", "accent": "violet", "snap": True,
                  "quality": 90, "recent_limit": 10, "autosave": 5, "panels": True, "control": False}
        dialog = PreferencesDialog(values)
        combo = dialog.language
        self.assertEqual([combo.itemData(i) for i in range(combo.count())],
                         [code for code, _name, _qt in LANGUAGES])
        self.assertEqual([combo.itemText(i) for i in range(combo.count())],
                         [name for _code, name, _qt in LANGUAGES])
        self.assertEqual(combo.currentData(), DEFAULT_LANGUAGE)
        avisos = []
        dialog.changed.connect(lambda key, value: avisos.append((key, value)))
        combo.setCurrentIndex(combo.findData("es"))
        APP.processEvents()
        self.assertEqual(avisos, [("language", "es")])
        dialog.deleteLater()
        APP.processEvents()
        set_language(SOURCE_LANGUAGE)


class Installer(unittest.TestCase):
    """O assistente de instalação é outro programa, com texto só dele."""

    def test_installer_text_is_translated(self):
        if sys.platform != "win32":
            self.skipTest("o assistente é só do Windows")
        set_language(DEFAULT_LANGUAGE)
        from ui.installer.wizard import InstallerWindow
        antes = set(requested())
        for removendo in (False, True):
            window = InstallerWindow(uninstall=removendo, light=False, integration={})
            window.show()
            APP.processEvents()
            window.hide()
            window.deleteLater()
            APP.processEvents()
        pedidas = requested() - antes
        self.assertTrue(pedidas, "o assistente não pediu nenhuma chave")
        for code, _name, _qt in LANGUAGES:
            if code == SOURCE_LANGUAGE:
                continue
            faltando = sorted(pedidas - set(CATALOGS[code]))
            self.assertEqual(faltando, [], f"{code}: {len(faltando)} chaves do instalador sem tradução")
        set_language(SOURCE_LANGUAGE)


class DisplayedLiterals(unittest.TestCase):
    """Nada vai para a tela sem passar por tr().

    `Coverage` só percorre a janela principal: um rótulo que mora num diálogo, ou
    uma lista de nomes que o motor manda, não aparece lá e escapa. Procurar no
    código os literais entregues às funções que mostram texto pega os dois casos
    sem precisar abrir cada diálogo.
    """

    MOSTRAM = frozenset({
        "setText", "setWindowTitle", "setToolTip", "setPlaceholderText", "setStatusTip", "setTitle",
        "addItem", "addItems", "addTab", "insertTab", "addAction", "setHeaderLabels", "setItemText",
        "addRow", "addButton", "setLabelText", "setButtonText", "setTabText", "setHeaderLabel",
        "information", "warning", "question", "critical", "about", "setInformativeText",
        "QLabel", "QPushButton", "QCheckBox", "QGroupBox", "QRadioButton", "QAction",
        "setPrefix", "setSuffix",
    })
    # Unidades, símbolos e o nome do programa: iguais nos três idiomas.
    IGUAIS = frozenset({" %", " px", " ppi", " min", " °", "#", "100%", "%", "·", "…", "—"})
    CONSTANTES = frozenset({"APP_NAME"})

    def test_no_literal_reaches_the_screen_untranslated(self):
        crus = []
        for arquivo in sorted((ROOT / "ui").rglob("*.py")):
            relativo = arquivo.relative_to(ROOT)
            # ui/locale é o catálogo e ui/automation é contrato de linha de comando, não tela.
            if relativo.parts[1] in {"locale", "automation"}:
                continue
            for no in ast.walk(ast.parse(arquivo.read_text(encoding="utf-8"))):
                if not isinstance(no, ast.Call):
                    continue
                nome = no.func.attr if isinstance(no.func, ast.Attribute) else getattr(no.func, "id", "")
                if nome not in self.MOSTRAM:
                    continue
                for arg in no.args:
                    if isinstance(arg, ast.Constant) and isinstance(arg.value, str):
                        if arg.value.strip() and arg.value not in self.IGUAIS:
                            crus.append(f"{relativo.as_posix()}:{arg.lineno}: {nome}({arg.value!r})")
                    elif isinstance(arg, ast.Name) and arg.id.isupper() and arg.id not in self.CONSTANTES:
                        crus.append(f"{relativo.as_posix()}:{arg.lineno}: {nome}({arg.id}) — tabela crua")
        self.assertEqual(crus, [], f"{len(crus)} textos chegam à tela sem tr()")


class EngineMessages(unittest.TestCase):
    """As mensagens que o motor manda (barra de status, diálogos) têm tradução.

    O motor manda o formato junto com os argumentos já convertidos, e o formato é
    a chave: um `editor_status` novo em C sem a entrada correspondente nos
    catálogos aparece em português no meio da interface em inglês. Procurar os
    literais no C pega isso sem precisar percorrer o caminho que os produz.
    """

    CHAMADA = re.compile(r"editor_(?:status|message)\s*\(\s*[^,]+,\s*")

    @staticmethod
    def formatos(texto, inicio):
        """Os literais do primeiro argumento: um só, ou os ramos de um ternário.

        Varre ciente de literais: há mensagens com vírgula no meio da frase, e
        cortar na primeira vírgula partiria a chave.
        """
        achados, atual, i, nivel = [], [], inicio, 0
        while i < len(texto):
            c = texto[i]
            if c == '"':
                j, pedaco = i + 1, []
                while j < len(texto) and texto[j] != '"':
                    if texto[j] == "\\":
                        pedaco.append(texto[j : j + 2])
                        j += 2
                    else:
                        pedaco.append(texto[j])
                        j += 1
                atual.append("".join(pedaco))
                i = j + 1
                continue
            if c in "([":
                nivel += 1
            elif c in ")]":
                if nivel == 0:
                    break
                nivel -= 1
            elif nivel == 0 and c == ",":
                break
            elif nivel == 0 and c in "?:" and atual:
                achados.append("".join(atual))
                atual = []
            i += 1
        if atual:
            achados.append("".join(atual))
        return achados

    def test_every_engine_message_is_translated(self):
        mensagens = {}
        for arquivo in sorted((ROOT / "src").rglob("*.c")):
            texto = arquivo.read_text(encoding="utf-8")
            for chamada in self.CHAMADA.finditer(texto):
                for cru in self.formatos(texto, chamada.end()):
                    chave = cru.encode().decode("unicode_escape").encode("latin1").decode("utf-8")
                    mensagens.setdefault(chave, arquivo.relative_to(ROOT).as_posix())
        self.assertGreater(len(mensagens), 100, "a varredura do C não achou as mensagens")
        for code, _name, _qt in LANGUAGES:
            if code == SOURCE_LANGUAGE:
                continue
            faltando = sorted(f"{onde}: {chave}" for chave, onde in mensagens.items() if chave not in CATALOGS[code])
            self.assertEqual(faltando, [], f"{code}: {len(faltando)} mensagens do motor sem tradução")

    def test_arguments_go_back_into_the_translated_message(self):
        set_language("en")
        self.addCleanup(set_language, SOURCE_LANGUAGE)
        montado = tr_message(
            "Aberto: a.png (4 × 2 px, 1 camada)", "Aberto: %s (%d × %d px, %d camada)%s%s",
            ["a.png", "4", "2", "1", "", ""])
        self.assertEqual(montado, "Opened: a.png (4 × 2 px, 1 layer)")

    def test_the_assembled_text_stands_in_when_the_parts_do_not_fit(self):
        set_language("en")
        self.addCleanup(set_language, SOURCE_LANGUAGE)
        montado = "texto já montado"
        self.assertEqual(tr_message(montado, "", []), montado)
        # a tradução espera dois argumentos e o motor mandou um
        self.assertEqual(tr_message(montado, "Aberto: %s (%d × %d px, %d camada)%s%s", ["a.png"]), montado)
        # e o contrário: argumentos sobrando
        self.assertEqual(tr_message(montado, "Salvo: %s", ["a.png", "b.png"]), montado)

    def test_a_per_cent_sign_is_not_an_argument(self):
        self.assertEqual(tr_message("", "100%% de %s", ["tinta"]), "100% de tinta")


if __name__ == "__main__":
    unittest.main(verbosity=2)
