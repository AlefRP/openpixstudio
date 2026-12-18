"""Leva 2b pela interface real (especificacao/21): várias camadas no painel Camadas,
vincular/alinhar/distribuir pelos menus, setas do Mover nas vinculadas, Navegador/Info
e o painel Canais."""

import ctypes as C
import os
from pathlib import Path
import sys
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent, QPoint, QPointF, Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication
from ui import native
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.components.channels_panel import channel_thumbnails
from ui.components.navigator import slider_to_zoom, zoom_to_slider
from ui.native import CMD, Engine
from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")


def block(r, g, b, size=4):
    return bytes((r, g, b, 255)) * (size * size)


class MultiLayersUI(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.resize(1280, 800)
        self.window.show()
        self.engine.call("new", 64, 32, 1)
        for name, x, y, color in (("A", 2, 4, (200, 0, 0)), ("B", 20, 10, (0, 200, 0)), ("C", 50, 16, (0, 0, 200))):
            self.assertTrue(self.engine.insert_image(block(*color), 4, 4, x, y, name))
        self.engine.call("setting", "snap", 0.0)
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

    def names(self, key):
        return [layer["name"] for layer in self.doc()["layers"] if layer.get(key)]

    def click_layer(self, name, modifier=Qt.KeyboardModifier.NoModifier):
        layers = self.window.studio.layers
        for row in range(layers.count()):
            item = layers.item(row)
            if item.data(Qt.ItemDataRole.UserRole + 1) == name:
                rect = layers.visualItemRect(item)
                QTest.mouseClick(layers.viewport(), Qt.MouseButton.LeftButton, modifier,
                                 QPoint(rect.left() + 80, rect.center().y()))
                APP.processEvents()
                return
        self.fail(f"camada {name} fora da lista")

    def trigger(self, key):
        action = self.window.registry.actions[key]
        self.assertTrue(action.isEnabled(), key)
        action.trigger()
        APP.processEvents()

    def x_of(self, name):
        return next(layer["x"] for layer in self.doc()["layers"] if layer["name"] == name)

    # ---- painel Camadas ----

    def test_ctrl_and_shift_click_pick_layers(self):
        self.click_layer("A")
        self.click_layer("C", Qt.KeyboardModifier.ControlModifier)
        self.assertEqual(self.names("picked"), ["A", "C"])
        self.assertEqual(self.doc()["layers"][self.doc()["active"]]["name"], "C")
        self.assertEqual(len(self.window.studio.layers.selectedItems()), 2)
        self.click_layer("A", Qt.KeyboardModifier.ShiftModifier)  # faixa de C até A
        self.assertEqual(self.names("picked"), ["A", "B", "C"])
        history = len(self.doc()["history"])
        self.click_layer("C")  # clique simples na ativa: fica só ela
        self.assertEqual(self.names("picked"), ["C"])
        self.assertEqual(len(self.doc()["history"]), history)  # escolher não entra no histórico
        self.assertEqual(len(self.window.studio.layers.selectedItems()), 1)

    def test_link_align_distribute_from_menus(self):
        self.click_layer("A")
        self.assertFalse(self.window.registry.actions["layer.link"].isEnabled())
        self.click_layer("C", Qt.KeyboardModifier.ControlModifier)
        self.assertFalse(self.window.registry.actions["layer.distribute_left"].isEnabled())
        self.trigger("layer.link")
        links = {layer["name"]: layer["link"] for layer in self.doc()["layers"]}
        self.assertTrue(links["A"] and links["A"] == links["C"] and not links["B"])
        texts = [self.window.studio.layers.item(r).text() for r in range(self.window.studio.layers.count())]
        self.assertTrue(any("vínculo" in text and "A" in text for text in texts))

        # setas do Mover levam as vinculadas mesmo com só uma escolhida
        self.click_layer("A")
        self.window.choose_tool(0)  # Mover
        canvas = self.window.canvas
        canvas.setFocus()
        QTest.keyClick(canvas, Qt.Key.Key_Right)
        APP.processEvents()
        self.assertEqual((self.x_of("A"), self.x_of("C")), (3, 51))
        self.assertEqual(self.x_of("B"), 20)

        self.click_layer("B", Qt.KeyboardModifier.ControlModifier)
        self.click_layer("C", Qt.KeyboardModifier.ControlModifier)
        self.assertEqual(self.names("picked"), ["A", "B", "C"])
        self.trigger("layer.align_picked_top")
        self.assertEqual({layer["y"] for layer in self.doc()["layers"][1:]}, {4})
        self.trigger("layer.distribute_hcenter")
        self.assertEqual(self.x_of("B"), 27)  # centros 5 e 53: o do meio vai a 29 → x = 27
        self.trigger("layer.unlink")
        self.assertFalse(any(layer["link"] for layer in self.doc()["layers"]))

    def test_delete_removes_picked_layers(self):
        self.click_layer("A")
        self.click_layer("B", Qt.KeyboardModifier.ControlModifier)
        self.window.run(CMD["LAYER_DELETE"])
        APP.processEvents()
        self.assertEqual([layer["name"] for layer in self.doc()["layers"][1:]], ["C"])
        self.window.run(CMD["UNDO"])
        self.assertEqual(len(self.doc()["layers"]), 4)

    def test_context_menu_keeps_the_pick(self):
        self.click_layer("A")
        self.click_layer("B", Qt.KeyboardModifier.ControlModifier)
        studio = self.window.studio
        menus = []
        studio.layerContextRequested.disconnect()  # sem o menu de verdade (exec bloquearia o teste)
        studio.layerContextRequested.connect(lambda index, point: menus.append(index))
        for row in range(studio.layers.count()):
            item = studio.layers.item(row)
            if item.data(Qt.ItemDataRole.UserRole + 1) == "A":
                studio.layer_context(studio.layers.visualItemRect(item).center())
        self.assertEqual(self.names("picked"), ["A", "B"])
        self.assertEqual(len(menus), 1)

    # ---- Navegador, Info e Canais ----

    def test_navigator_moves_the_view(self):
        navigator = self.window.navigator
        self.assertEqual(zoom_to_slider(slider_to_zoom(150)), 150)
        navigator.viewRequested.emit(4.0, 10.0, 8.0)
        doc = self.doc()
        self.assertAlmostEqual(doc["zoom"], 4.0)
        width, height = self.window.canvas.width() - 20, self.window.canvas.height() - 20
        self.assertAlmostEqual((width / 2 - doc["x"]) / doc["zoom"], 10.0, places=3)
        self.assertAlmostEqual((height / 2 - doc["y"]) / doc["zoom"], 8.0, places=3)
        self.assertEqual(navigator.zoom_label.text(), "400%")
        visible = navigator.view.visible
        self.assertAlmostEqual(visible.center().x(), 10.0, places=3)
        # clicar na miniatura centraliza naquele ponto, mantendo o zoom
        self.window.studio.color_tabs.setCurrentWidget(navigator)
        APP.processEvents()
        target = navigator.view._target()
        QTest.mouseClick(navigator.view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         QPoint(int(target.left() + target.width() * 0.75), int(target.center().y())))
        APP.processEvents()
        doc = self.doc()
        self.assertAlmostEqual(doc["zoom"], 4.0)
        self.assertAlmostEqual((width / 2 - doc["x"]) / doc["zoom"], 48.0, delta=1.0)
        history = len(doc["history"])
        navigator.zoom_in.click()
        self.assertGreater(self.doc()["zoom"], 4.0)
        self.assertEqual(len(self.doc()["history"]), history)  # a vista não entra no histórico

    def test_info_reads_pointer_and_sizes(self):
        navigator = self.window.navigator
        doc = self.doc()
        point = QPointF(doc["x"] + 3.5 * doc["zoom"], doc["y"] + 5.5 * doc["zoom"])
        self.window.canvas.hovered.emit(point)
        self.assertEqual(navigator.values["position"].text(), "X 3   Y 5")
        self.assertEqual(navigator.values["color"].text(), "R 200  G 0  B 0  A 255")
        self.window.canvas.hovered.emit(None)
        self.assertEqual(navigator.values["position"].text(), "—")
        self.assertIn("64 × 32 px", navigator.values["document"].text())
        self.window.run(CMD["SELECT_ALL"])
        self.assertEqual(navigator.values["selection"].text(), "64 × 32 px em (0, 0)")

    def test_channels_panel_loads_channel_as_selection(self):
        panel = self.window.channels_panel
        self.window.studio.document_tabs.setCurrentWidget(panel)
        APP.processEvents()
        self.assertEqual([panel.list.item(r).text() for r in range(4)], ["RGB", "Vermelho", "Verde", "Azul"])
        self.assertEqual(len(channel_thumbnails(self.window.canvas.image)), 4)
        history = len(self.doc()["history"])
        panel.loadRequested.emit(1)  # vermelho
        doc = self.doc()
        self.assertTrue(doc["selection"])
        self.assertEqual(len(doc["history"]), history + 1)
        mask, width, height = self.engine.selection_mask()
        self.assertEqual((width, height), (64, 32))
        self.assertEqual(mask[5 * 64 + 3], 200)  # dentro do bloco vermelho
        self.assertEqual(mask[12 * 64 + 22], 0)  # bloco verde: nada de vermelho

        self.engine.call("channel", native.CHANNEL_SAVE, -1, native.SEL_REPLACE, 0, "Alfa 1")
        self.window.run(CMD["DESELECT"])
        self.assertEqual(panel.list.count(), 5)
        panel.loadRequested.emit(4)
        self.assertTrue(self.doc()["selection"])
        panel.list.setCurrentRow(4)
        self.assertTrue(panel.delete_button.isEnabled())
        panel.delete_button.click()
        self.assertEqual(self.doc()["channels"], [])


if __name__ == "__main__":
    unittest.main()
