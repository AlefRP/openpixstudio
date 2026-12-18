"""Leva 2 pela interface real e pela fronteira Python/C (especificacao/17).

Recorte, preenchimento, guias e encaixe, canais, máscara rápida, pintura na
máscara, quatro cantos, transformar seleção e atalhos de arquivo.
"""

import ctypes as C
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent, QPoint, QPointF, Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QDialog, QFileDialog, QMessageBox
from ui import native
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.dialogs.fill_layer import FillLayerDialog
from ui.features.channels import ChannelDialog
from ui.features.transform import DISTORT
from ui.native import CMD, Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")


class CompositionUI(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.show()
        self.engine.call("new", 40, 30, 1)  # transparente
        self.window.refresh()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    # ---- utilidades ----

    def doc(self):
        return self.engine.state()["doc"]

    def pixel(self, x, y):
        d = self.doc()
        data = C.string_at(self.engine.call("pixels"), d["w"] * d["h"] * 4)
        i = (y * d["w"] + x) * 4
        return tuple(data[i:i + 4])

    def screen(self, x, y):
        """Ponto do documento em coordenadas do canvas (réguas de 20 px)."""
        d = self.doc()
        return QPoint(round(d["x"] + 20 + x * d["zoom"]), round(d["y"] + 20 + y * d["zoom"]))

    def select(self, x, y, w, h):
        self.window.choose_tool(1)
        self.engine.call("setting", "snap", 0.0)
        canvas = self.window.canvas
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=self.screen(x, y))
        QTest.mouseMove(canvas, self.screen(x + w, y + h))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=self.screen(x + w, y + h))
        self.engine.call("setting", "snap", 1.0)
        self.window.refresh()

    def fill_active(self, rgb):
        self.engine.call("color", 0, *rgb)
        self.window.run(CMD["FILL_FG"])

    # ---- recorte e preenchimento ----

    def test_clipping_mask_through_actions(self):
        self.select(0, 0, 20, 30)
        self.window.run(CMD["LAYER_NEW"])
        self.fill_active((255, 0, 0))               # base: metade esquerda vermelha
        self.window.run(CMD["DESELECT"])
        self.window.run(CMD["LAYER_NEW"])
        self.fill_active((0, 0, 255))               # camada azul inteira
        self.assertTrue(self.window.actions["layer.clip"].isEnabled())
        self.window.actions["layer.clip"].trigger()
        layers = self.doc()["layers"]
        self.assertTrue(layers[-1]["clipped"] and layers[-2]["clip_base"])
        self.assertEqual(self.pixel(5, 5), (0, 0, 255, 255))
        self.assertEqual(self.pixel(30, 5)[3], 0)
        item = self.window.layers.item(0)
        self.assertIn("»", item.text())
        self.assertIn("recorte", item.text())
        self.assertTrue(self.window.actions["layer.unclip"].isEnabled())
        self.window.actions["layer.unclip"].trigger()
        self.assertFalse(self.doc()["layers"][-1]["clipped"])
        self.assertEqual(self.pixel(30, 5)[2], 255)

    def test_fill_layers_dialog_and_edit(self):
        spec = self.engine.fill_default(native.FILL_SOLID)
        self.assertEqual(spec["kind"], native.FILL_SOLID)
        self.engine.call("color", 0, 10, 200, 30)

        def accept_solid(dialog):
            dialog.color.color.setRgb(10, 200, 30)
            return QDialog.DialogCode.Accepted

        with patch.object(FillLayerDialog, "exec", accept_solid):
            self.window.actions["fill.new_solid"].trigger()
        layer = self.doc()["layers"][-1]
        self.assertEqual(layer["kind"], native.KIND_FILL)
        self.assertEqual(self.pixel(39, 29), (10, 200, 30, 255))
        self.assertIn("preenchimento", self.window.layers.item(0).text())

        def accept_gradient(dialog):
            dialog.gradient.setCurrentIndex(0)
            dialog.angle.setValue(0)
            dialog.gradient_editor.set_stops([[0, 0, 0, 0, 1], [1, 1, 1, 1, 1]])
            return QDialog.DialogCode.Accepted

        gradient = self.engine.fill_default(native.FILL_GRADIENT)
        self.assertTrue(self.engine.set_fill_layer(self.doc()["active"], gradient))  # vira degradê
        self.window.refresh()  # chamada direta ao motor: a janela precisa ver o estado novo
        with patch.object(FillLayerDialog, "exec", accept_gradient):
            self.window.actions["fill.edit"].trigger()
        self.assertLess(self.pixel(0, 15)[0], 20)
        self.assertGreater(self.pixel(39, 15)[0], 235)
        history = self.doc()["history"]
        self.assertEqual(history[-1], "Editar preenchimento")
        bad = dict(gradient, scale=0.0)
        self.assertFalse(self.engine.set_fill_layer(self.doc()["active"], bad))
        self.assertEqual(self.doc()["history"], history)
        self.assertTrue(self.window.actions["layer.rasterize"].isEnabled())
        self.window.actions["layer.rasterize"].trigger()
        self.assertEqual(self.doc()["layers"][-1]["kind"], native.KIND_RASTER)

    # ---- guias e encaixe ----

    def test_guides_from_ruler_move_and_delete(self):
        canvas = self.window.canvas
        start = QPoint(5, 200)  # régua da esquerda: guia vertical
        target = self.screen(12, 10)
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=start)
        QTest.mouseMove(canvas, target)
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=target)
        guides = self.doc()["guides"]
        self.assertEqual(len(guides), 1)
        self.assertEqual(guides[0][0], 1)
        self.assertAlmostEqual(guides[0][1], 12.0)
        self.assertEqual(self.doc()["history"][-1], "Nova guia")
        # ferramenta Mover: arrastar a guia e soltar sobre a régua exclui
        self.window.choose_tool(0)
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=self.screen(12, 15))
        QTest.mouseMove(canvas, self.screen(20, 15))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=self.screen(20, 15))
        self.assertAlmostEqual(self.doc()["guides"][0][1], 20.0)
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=self.screen(20, 15))
        QTest.mouseMove(canvas, QPoint(5, 100))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=QPoint(5, 100))
        self.assertEqual(self.doc()["guides"], [])
        # guia travada: a régua não cria
        self.window.actions["guides.lock"].setChecked(True)
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=start)
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=target)
        self.assertEqual(self.doc()["guides"], [])

    def test_snap_settings_follow_menus_and_grid(self):
        view = self.engine.state()["view"]
        self.assertEqual((view["snap"], view["snap_guides"], view["snap_bounds"], view["snap_grid"]), (1, 1, 1, 0))
        self.window.actions["view.grid"].setChecked(True)  # grade à mostra: o encaixe nela passa a valer
        self.window.refresh()
        self.assertEqual(self.engine.state()["view"]["snap_grid"], 1)
        self.window.actions["snap.snap_grid"].setChecked(False)
        self.assertEqual(self.engine.state()["view"]["snap_grid"], 0)
        self.window.actions["snap.toggle"].setChecked(False)
        self.assertEqual(self.engine.state()["view"]["snap"], 0)

    # ---- canais, máscara rápida e pintura na máscara ----

    def test_channels_dialogs(self):
        self.select(5, 5, 10, 10)
        self.assertTrue(self.window.actions["channel.save"].isEnabled())

        def save(dialog):
            dialog.name.setText("Janela")
            return QDialog.DialogCode.Accepted

        with patch.object(ChannelDialog, "exec", save):
            self.window.actions["channel.save"].trigger()
        self.assertEqual(self.doc()["channels"], ["Janela"])
        self.window.run(CMD["DESELECT"])
        self.assertFalse(self.doc()["selection"])

        def load_inverted(dialog):
            dialog.invert.setChecked(True)
            return QDialog.DialogCode.Accepted

        with patch.object(ChannelDialog, "exec", load_inverted):
            self.window.actions["channel.load"].trigger()
        self.assertEqual(self.doc()["selection_bounds"], [0, 0, 40, 30])
        self.assertEqual(self.doc()["history"][-1], "Carregar seleção")

    def test_quick_mask_and_mask_painting(self):
        self.engine.call("new", 40, 30, 0)  # fundo branco
        self.window.refresh()
        before = self.pixel(10, 10)
        self.window.actions["selection.quick_mask"].setChecked(True)
        self.assertTrue(self.doc()["quick_mask"])
        self.window.choose_tool(7)
        self.engine.call("color", 0, 0, 0, 0)
        self.engine.call("setting", "size", 6.0)
        canvas = self.window.canvas
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=self.screen(5, 10))
        QTest.mouseMove(canvas, self.screen(35, 10))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=self.screen(35, 10))
        tinted = self.pixel(20, 10)
        self.assertGreater(tinted[0], tinted[1] + 60)  # o que saiu da seleção aparece avermelhado
        self.assertEqual(self.pixel(20, 25), before)
        self.assertEqual(self.doc()["history"][-1], "Máscara rápida")
        self.window.actions["selection.quick_mask"].setChecked(False)
        self.assertFalse(self.doc()["quick_mask"])
        self.assertEqual(self.pixel(20, 10), before)  # a tinta é só apresentação
        self.assertTrue(self.doc()["selection"])
        # pintar na máscara de camada
        self.window.run(CMD["DESELECT"])
        self.window.run(CMD["LAYER_NEW"])
        self.fill_active((0, 0, 255))
        self.assertFalse(self.window.actions["mask.paint"].isEnabled())
        self.window.actions["mask.reveal"].trigger()
        self.assertTrue(self.window.actions["mask.paint"].isEnabled())
        self.window.actions["mask.paint"].setChecked(True)
        self.assertEqual(self.doc()["paint_target"], native.TARGET_MASK)
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=self.screen(5, 20))
        QTest.mouseMove(canvas, self.screen(35, 20))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=self.screen(35, 20))
        self.assertEqual(self.doc()["history"][-1], "Pintar máscara")
        self.assertGreater(self.pixel(20, 20)[0], 200)  # a máscara escondeu o azul: aparece o branco
        self.assertEqual(self.pixel(20, 5)[2], 255)

    # ---- quatro cantos e seleção ----

    def test_distort_and_selection_transform(self):
        self.window.run(CMD["LAYER_NEW"])
        self.fill_active((200, 30, 30))
        transform = self.window.canvas.transform
        self.assertTrue(transform.begin(DISTORT))
        transform.quad = [QPointF(0, 0), QPointF(40, 0), QPointF(50, 35), QPointF(-5, 30)]
        transform.render_preview()
        self.assertTrue(transform.valid)
        transform.commit()
        layer = self.doc()["layers"][-1]
        self.assertEqual((layer["x"], layer["y"], layer["w"], layer["h"]), (-5, 0, 55, 35))
        self.assertEqual(self.doc()["history"][-1], "Transformar camada")
        # forma cruzada: inválida, nada muda
        self.assertTrue(transform.begin(DISTORT))
        transform.quad = [QPointF(0, 0), QPointF(40, 30), QPointF(40, 0), QPointF(0, 30)]
        transform.render_preview()
        self.assertFalse(transform.valid)
        transform.cancel()
        self.assertEqual(self.doc()["history"][-1], "Transformar camada")
        # seleção: o quadro anda, os pixels não
        self.select(2, 2, 10, 10)
        self.assertTrue(self.window.actions["selection.transform"].isEnabled())
        self.window.actions["selection.transform"].trigger()
        self.assertTrue(transform.active and transform.target == "selection")
        transform.dx, transform.dy = 8, 4
        transform.commit()
        self.assertEqual(self.doc()["selection_bounds"], [10, 6, 10, 10])
        self.assertEqual(self.doc()["history"][-1], "Transformar seleção")

    # ---- arquivo ----

    def test_place_image_as_layer(self):
        from PySide6.QtGui import QColor, QImage

        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as folder:
            path = str(Path(folder) / "gerada.png")
            image = QImage(6, 4, QImage.Format.Format_RGBA8888)
            image.fill(QColor(0, 180, 0))
            self.assertTrue(image.save(path))
            layers = len(self.doc()["layers"])
            self.assertTrue(self.window.actions["file.place"].isEnabled())
            with patch.object(QFileDialog, "getOpenFileName", return_value=(path, "")):
                self.window.actions["file.place"].trigger()
            placed = self.doc()["layers"][self.doc()["active"]]
            self.assertEqual(len(self.doc()["layers"]), layers + 1)
            self.assertEqual((placed["name"], placed["w"], placed["h"]), ("gerada", 6, 4))
            self.assertEqual(self.doc()["history"][-1], "Inserir camada")
            with patch.object(QMessageBox, "warning") as warning:  # arquivo ruim: aviso, documento igual
                self.window.place_image(str(Path(folder) / "nao-existe.png"))
            warning.assert_called_once()
            self.assertEqual(len(self.doc()["layers"]), layers + 1)

    def test_save_copy_revert_recent_and_close_all(self):
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as folder:
            project = str(Path(folder) / "obra.opx")
            copy = str(Path(folder) / "obra cópia.opx")
            with patch.object(QFileDialog, "getSaveFileName", return_value=(project, "")):
                self.assertTrue(self.window.save_document())
            self.assertEqual(self.window.recent_files[0], str(Path(project)))
            self.window.run(CMD["LAYER_NEW"])
            self.assertTrue(self.engine.state()["sessions"][0]["dirty"])
            with patch.object(QFileDialog, "getSaveFileName", return_value=(copy, "")):
                self.window.actions["file.save_copy"].trigger()
            session = self.engine.state()["sessions"][0]
            self.assertTrue(Path(copy).exists())
            self.assertTrue(session["dirty"] and session["path"].endswith("obra.opx"))
            self.assertTrue(self.window.actions["file.revert"].isEnabled())
            with patch.object(QMessageBox, "question", return_value=QMessageBox.StandardButton.Yes):
                self.window.actions["file.revert"].trigger()
            session = self.engine.state()["sessions"][-1]
            self.assertFalse(session["dirty"])
            self.assertEqual(len(self.doc()["layers"]), 1)
            self.window.open_files([copy])
            self.assertEqual(self.window.recent_files[0], str(Path(copy)))
            self.assertEqual(len(self.engine.state()["sessions"]), 2)
            self.window.actions["file.close_all"].trigger()
            self.assertEqual(self.engine.state()["sessions"], [])


class ProjectV4Boundary(unittest.TestCase):
    """O que a leva 2 grava sobrevive a salvar e abrir pelo motor."""

    def test_roundtrip_through_engine(self):
        engine = Engine()
        try:
            engine.call("new", 30, 20, 1)
            engine.call("command", CMD["LAYER_NEW"])
            engine.call("command", CMD["LAYER_NEW"])
            self.assertTrue(engine.call("layer_clip", 2, 1))
            spec = engine.fill_default(native.FILL_GRADIENT)
            spec.update(gradient=4, angle=30.0, scale=2.0, reverse=True)
            self.assertTrue(engine.set_fill_layer(-1, spec))
            self.assertTrue(engine.call("guide", native.GUIDE_ADD, -1, 0, 7.5))
            engine.call("command", CMD["SELECT_ALL"])
            self.assertTrue(engine.call("channel", native.CHANNEL_SAVE, -1, native.SEL_REPLACE, 0, "Tudo"))
            with tempfile.TemporaryDirectory(prefix="openpixstudio-") as folder:
                path = str(Path(folder) / "v4.opx")
                self.assertTrue(engine.call("save", path, 0))
                self.assertEqual(Path(path).read_bytes()[4], 4)
                self.assertTrue(engine.call("open", path))
            doc = engine.state()["doc"]
            self.assertTrue(doc["layers"][2]["clipped"])
            fill = doc["layers"][3]["fill"]
            self.assertEqual((fill["gradient"], fill["reverse"]), (4, True))
            self.assertAlmostEqual(fill["angle"], 30.0)
            self.assertEqual(doc["guides"], [[0, 7.5]])
            self.assertEqual(doc["channels"], ["Tudo"])
        finally:
            engine.close()


if __name__ == "__main__":
    unittest.main()
