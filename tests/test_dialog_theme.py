"""Diálogos seguem o tema da janela principal: barra de título nativa e textos do Qt em português.

A cor real da barra só existe no Windows (DWM); aqui, no modo offscreen, confere-se
quem recebe o tema e quando. A verificação na tela é feita à parte (ver especificacao/11).
"""

import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent, Qt
from PySide6.QtWidgets import QApplication, QDialog, QMenu, QMessageBox, QWidget
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.components import title_bar
from ui.components.title_bar import has_native_caption
from ui.translations import install_translations
from ui.native import Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])


class DialogTheme(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)

    def tearDown(self):
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    def test_which_windows_have_a_system_caption(self):
        dialog = QDialog(self.window)
        menu = QMenu(self.window)
        tool = QWidget(self.window, Qt.WindowType.Tool)
        frameless = QWidget(None, Qt.WindowType.Window | Qt.WindowType.FramelessWindowHint)
        child = QWidget(self.window)
        self.assertTrue(has_native_caption(dialog))
        self.assertTrue(has_native_caption(tool))
        self.assertFalse(has_native_caption(menu))
        self.assertFalse(has_native_caption(frameless))
        self.assertFalse(has_native_caption(child))
        if sys.platform != "darwin":
            self.assertFalse(has_native_caption(self.window))  # a principal desenha a própria barra
        frameless.deleteLater()

    def test_dialogs_get_the_current_theme_when_shown_and_after_a_switch(self):
        with patch.object(title_bar, "theme_native_caption") as paint:
            box = QMessageBox(QMessageBox.Icon.Question, "Salvar alterações?", "Teste",
                              QMessageBox.StandardButton.Save | QMessageBox.StandardButton.Cancel, self.window)
            box.show()
            APP.processEvents()
            self.assertTrue(any(call.args == (box, False) for call in paint.call_args_list))
            paint.reset_mock()
            self.window.set_theme(True)  # diálogo aberto acompanha a troca de tema
            self.assertTrue(any(call.args == (box, True) for call in paint.call_args_list))
            box.close()
            paint.reset_mock()
            QMenu(self.window).show()  # menus não têm barra de título
            APP.processEvents()
            self.assertFalse(paint.called)

    def test_qt_texts_in_portuguese(self):
        translator = install_translations(APP)
        self.assertIsNotNone(translator, "qtbase_pt_BR.qm não encontrado no PySide6 instalado")
        try:
            box = QMessageBox(QMessageBox.Icon.Question, "t", "t",
                              QMessageBox.StandardButton.Save | QMessageBox.StandardButton.Discard
                              | QMessageBox.StandardButton.Cancel)
            texts = [box.button(b).text().replace("&", "") for b in (
                QMessageBox.StandardButton.Save, QMessageBox.StandardButton.Discard, QMessageBox.StandardButton.Cancel)]
            self.assertEqual(texts, ["Salvar", "Descartar", "Cancelar"])
            box.deleteLater()
        finally:
            APP.removeTranslator(translator)

    def test_message_box_icons_follow_the_theme(self):
        """Pergunta, aviso, informação e erro usam ícones do tema, não os do sistema."""
        from ui.style import MESSAGE_ICON_SIZE
        from ui.themes import tokens

        for light in (False, True):
            self.window.set_theme(light)
            t = tokens(light)
            for icon, role in ((QMessageBox.Icon.Question, "strong"), (QMessageBox.Icon.Warning, "accent")):
                with self.subTest(light=light, icon=icon):
                    box = QMessageBox(icon, "t", "t", QMessageBox.StandardButton.Ok, self.window)
                    image = box.iconPixmap().toImage()
                    self.assertEqual(image.width(), MESSAGE_ICON_SIZE)
                    colors = {image.pixelColor(x, y).name() for x in range(image.width())
                              for y in range(image.height()) if image.pixelColor(x, y).alpha() == 255}
                    self.assertIn(getattr(t, role), colors)
                    box.deleteLater()


if __name__ == "__main__":
    unittest.main()
