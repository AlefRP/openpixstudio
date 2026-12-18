"""End-to-end Qt/native integration; run with the local UI virtualenv."""

import ctypes as C
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from PySide6.QtCore import QEvent, Qt, QPoint, QTimer
from PySide6.QtGui import QFontDatabase
from PySide6.QtWidgets import (QApplication, QDoubleSpinBox, QSpinBox, QLineEdit, QFileDialog, QDialog,
                               QPushButton)
from PySide6.QtTest import QTest
from ui.native import (Engine, CMD, FORMAT_JPEG, LAYER_LOCKED, TOOLS, TOOL_DIRECT_SELECT, TOOL_PEN, TOOL_SHAPE_LINE,
                       TOOL_SHAPE_POLYGON, TOOL_SHAPE_RECT)
from ui.translations import SOURCE_LANGUAGE, set_language

# As asserções deste arquivo são sobre os rótulos como estão no código, em
# português; a cobertura dos catálogos fica em tests/test_i18n.py. Precisa valer
# antes de importar a janela: há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.window import Window

APP = QApplication.instance() or QApplication([])
APP.setStyle("Fusion")
if not QFontDatabase.families():
    QFontDatabase.addApplicationFont("C:/Windows/Fonts/segoeui.ttf")


class EditorIntegration(unittest.TestCase):
    def setUp(self):
        self.engine = Engine()
        self.window = Window(self.engine, restore=False)
        self.window.show()
        APP.processEvents()
        self.engine.call("new", 128, 96, 0)
        self.window.refresh()
        APP.processEvents()

    def tearDown(self):
        self.window.hide()
        self.window.deleteLater()
        # sem isto as janelas se acumulam e cada troca de tema re-estiliza todas elas
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.engine.close()

    def pixels(self):
        d = self.engine.state()["doc"]
        return C.string_at(self.engine.call("pixels"), d["w"] * d["h"] * 4)

    def test_paint_undo_and_redo_through_qt(self):
        before = self.pixels()
        d = self.engine.state()["doc"]
        canvas = self.window.canvas
        start = QPoint(
            round(d["x"] + 20 + 30 * d["zoom"]), round(d["y"] + 20 + 30 * d["zoom"])
        )
        end = start + QPoint(25, 10)
        self.window.choose_tool(7)
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=start)
        QTest.mouseMove(canvas, end)
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=end)
        painted = self.pixels()
        self.assertNotEqual(before, painted)
        QTest.keyClick(canvas, Qt.Key.Key_Z, Qt.KeyboardModifier.ControlModifier)
        self.assertEqual(before, self.pixels())
        self.window.run(CMD["REDO"])
        self.assertEqual(painted, self.pixels())

    def test_brush_size_shortcuts_through_qt(self):
        self.window.choose_tool(7)
        before = self.pixels()
        initial = self.engine.state()["settings"]["size"]
        history = self.engine.state()["doc"]["history"]
        QTest.keyClick(self.window.canvas, Qt.Key.Key_BracketRight)
        larger = self.engine.state()["settings"]["size"]
        self.assertGreater(larger, initial)
        QTest.keyClick(self.window.canvas, Qt.Key.Key_BracketLeft)
        self.assertLess(self.engine.state()["settings"]["size"], larger)
        self.assertEqual(before, self.pixels())
        self.assertEqual(history, self.engine.state()["doc"]["history"])
        self.engine.call("modal", 1)
        blocked = self.engine.state()["settings"]["size"]
        QTest.keyClick(self.window.canvas, Qt.Key.Key_BracketRight)
        self.assertEqual(blocked, self.engine.state()["settings"]["size"])
        self.engine.call("modal", 0)

    def test_layers_project_roundtrip_and_unicode(self):
        self.window.run(CMD["LAYER_NEW"])
        self.engine.call("layer", 1, 5, 0, 'Cor ação "azul"')
        self.engine.call("color", 0, 20, 90, 220)
        self.window.run(CMD["FILL_FG"])
        filled = self.pixels()
        self.engine.call("layer", 1, 1, 0, None)
        self.assertNotEqual(filled, self.pixels())
        self.engine.call("layer", 1, 1, 1, None)
        self.engine.call("layer", 1, 3, 0.6, None)
        expected = self.pixels()
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            path = str(Path(directory) / "edição.opx")
            self.assertEqual(self.engine.call("save", path, 0), 1)
            self.assertFalse(self.engine.state()["sessions"][0]["dirty"])
            self.engine.call("close", 0, 1)
            self.assertEqual(self.engine.call("open", path), 1)
            self.assertEqual(expected, self.pixels())
            layers = self.engine.state()["doc"]["layers"]
            self.assertEqual(layers[1]["name"], 'Cor ação "azul"')
            self.assertAlmostEqual(layers[1]["opacity"], 0.6, places=5)

    def effect_command(self, effect_id):
        return next(e["command"] for e in self.engine.catalog() if e["id"] == effect_id)

    def drive_dialog(self, action):
        """Roda `action(dialog)` no diálogo modal e garante que ele feche, mesmo se a verificação falhar."""
        failures = []

        def step():
            dialog = APP.activeModalWidget()
            try:
                self.assertIsInstance(dialog, QDialog)
                action(dialog)
            except Exception as error:  # repassado depois que exec() voltar
                failures.append(error)
                if dialog:
                    dialog.reject()

        QTimer.singleShot(0, step)
        return failures

    def test_effect_preview_cancel_and_commit_dialog(self):
        before = self.pixels()
        command = self.effect_command("brightness_contrast")
        seen = {}

        def cancel(dialog):
            dialog.findChildren(QSpinBox)[0].setValue(-70)
            QTest.qWait(120)  # a prévia junta as mudanças por alguns milissegundos
            seen["preview"] = self.pixels()
            dialog.reject()

        failures = self.drive_dialog(cancel)
        self.window.run(command)
        self.assertFalse(failures, failures)
        self.assertNotEqual(before, seen["preview"])
        self.assertEqual(before, self.pixels())

        def commit(dialog):
            dialog.findChildren(QSpinBox)[0].setValue(-70)
            dialog.accept()

        failures = self.drive_dialog(commit)
        self.window.run(command)
        self.assertFalse(failures, failures)
        self.assertNotEqual(before, self.pixels())
        self.window.run(CMD["UNDO"])
        self.assertEqual(before, self.pixels())

    def canvas_bytes(self):
        """Cópia RGBA que a tela pinta (Canvas.image)."""
        image = self.window.canvas.image
        return bytes(image.constBits())[: image.sizeInBytes()]

    def test_pixels_since_reports_changed_area(self):
        """P2-6: o motor diz o que mudou desde o quadro copiado; a tela copia só isso."""
        d = self.engine.state()["doc"]
        frame, rect = C.c_uint(0), (C.c_int * 4)()
        self.engine.call("pixels_since", C.byref(frame), rect)
        self.assertEqual(list(rect), [0, 0, d["w"], d["h"]])  # sem cópia anterior: tudo
        self.engine.call("pixels_since", C.byref(frame), rect)
        self.assertEqual(rect[2], 0)  # nada mudou
        canvas = self.window.canvas
        start = QPoint(round(d["x"] + 20 + 30 * d["zoom"]), round(d["y"] + 20 + 30 * d["zoom"]))
        self.window.choose_tool(7)
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=start)
        self.engine.call("pixels_since", C.byref(frame), rect)
        x, y, w, h = rect
        self.assertTrue(0 < w < d["w"] and 0 < h < d["h"], list(rect))
        self.assertTrue(x <= 30 < x + w and y <= 30 < y + h, list(rect))
        # soltar no mesmo ponto não pinta nada novo: o estado entra no histórico sem recompor
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=start)
        self.engine.call("pixels_since", C.byref(frame), rect)
        self.assertTrue(rect[2] < d["w"] and rect[3] < d["h"], list(rect))
        stale = C.c_uint(1)  # um quadro antigo demais: tudo de novo
        for _ in range(20):
            self.engine.call("color", 0, 10, 20, 30)
            self.window.run(CMD["FILL_FG"])
            self.engine.call("pixels")
        self.engine.call("pixels_since", C.byref(stale), rect)
        self.assertEqual(list(rect), [0, 0, d["w"], d["h"]])
        self.window.refresh()
        self.assertEqual(self.pixels(), self.canvas_bytes())

    def test_effect_preview_slices_and_partial_canvas_copy(self):
        """P2-1/P2-6: o desfoque numa imagem de vários blocos chega em fatias, a tela copia só a
        área que mudou e fica igual à composição; OK grava um estado; desfazer volta."""
        # Grande o bastante para o orçamento de 1 ms acabar antes de todos os blocos
        # mesmo num Apple Silicon rápido (abaixo do limiar da GPU no Windows).
        w, h = 1900, 1900
        self.engine.call("new", w, h, 0)
        row_a = bytes(v for x in range(w) for v in ((x * 7) % 256, (x // 3) % 256, 255 - x % 256, 255))
        row_b = bytes(v for x in range(w) for v in (255 - (x * 5) % 256, 40, (x * 3) % 256, 255))
        data = b"".join(row_a if (y // 16) % 2 else row_b for y in range(h))
        self.assertTrue(self.engine.insert_image(data, w, h, 0, 0, "Listras"))
        self.window.refresh()
        APP.processEvents()
        before = self.pixels()
        self.assertEqual(before, self.canvas_bytes())
        history = len(self.engine.state()["doc"]["history"])
        steps, seen = [], {}
        call = self.engine.call

        def counting(name, *args):
            result = call(name, *args)
            if name == "effect_step":
                steps.append(result)
            return result

        def drive(dialog):
            # Raio alto: o orçamento de 1 ms precisa acabar antes do fim da prévia
            # mesmo num Apple Silicon rápido, senão não há fatias para conferir.
            dialog.findChildren(QDoubleSpinBox)[0].setValue(40.0)
            deadline = time.monotonic() + 20
            QTest.qWait(60)  # junta as mudanças (30 ms) e começa as fatias
            while dialog.preview_slices.isActive() and time.monotonic() < deadline:
                QTest.qWait(10)
            seen["preview"] = self.pixels()
            seen["canvas"] = self.canvas_bytes()
            dialog.accept()

        with patch("ui.dialogs.effects.SLICE_MS", 1), patch.object(self.engine, "call", side_effect=counting):
            failures = self.drive_dialog(drive)
            self.window.run(self.effect_command("gaussian_blur"))
        self.assertFalse(failures, failures)
        self.assertIn(1, steps)  # houve fatias com blocos ainda por fazer
        self.assertEqual(steps[-1], 0)
        self.assertNotEqual(before, seen["preview"])
        self.assertEqual(seen["preview"], seen["canvas"])  # a cópia por área bate com o motor
        self.assertEqual(seen["preview"], self.pixels())  # confirmar não muda a prévia terminada
        self.assertEqual(len(self.engine.state()["doc"]["history"]), history + 1)
        self.window.run(CMD["UNDO"])
        self.window.refresh()
        self.assertEqual(before, self.pixels())
        self.assertEqual(before, self.canvas_bytes())

    def test_transform_preview_copies_changed_area(self):
        """P2-2: cada quadro da prévia de transformação refaz e copia só a área que mudou; a
        imagem mostrada continua igual à composição do motor quadro a quadro."""
        w, h = 32, 24
        rgba = b"".join(bytes((x * 8, y * 10, 200, 255)) for y in range(h) for x in range(w))
        self.assertTrue(self.engine.insert_image(rgba, w, h, 40, 24, "Selo"))
        self.window.refresh()
        transform = self.window.canvas.transform
        self.assertTrue(transform.begin())
        d = self.engine.state()["doc"]
        rect = (C.c_int * 4)()
        for frame, (sx, angle, dx, dy) in enumerate(((1.0, 0.0, 3, 2), (1.3, 15.0, 10, 4), (0.7, -20.0, -5, 8))):
            transform.sx = transform.sy = sx
            transform.angle, transform.dx, transform.dy = angle, dx, dy
            transform.render_preview()
            self.assertTrue(self.engine.call("transform_preview_area", rect))
            if frame:
                self.assertLess(rect[2] * rect[3], d["w"] * d["h"], list(rect))
            shown = transform.preview
            pointer = self.engine.call("transform_preview", sx, sx, angle, dx, dy)
            engine = C.string_at(pointer, d["w"] * d["h"] * 4)
            self.assertEqual(bytes(shown.constBits())[: shown.sizeInBytes()], engine)
        transform.cancel()
        self.assertTrue(transform.preview.isNull())
        self.assertFalse(self.engine.call("transform_preview_area", rect))  # cancelar solta a moldura

    def test_effect_dialog_pages_and_kernel_grid(self):
        """Leva 4: páginas por lista (misturador de canais) e grade 5 × 5 (Personalizado)."""
        seen = {}

        def mixer(dialog):
            from PySide6.QtWidgets import QComboBox

            visible = lambda: sum(1 for page in dialog.param_pages if not page[1].isHidden())
            seen["pages"] = len(dialog.param_pages)
            seen["visible_red"] = visible()
            output = next(c for c in dialog.findChildren(QComboBox) if c.count() == 4)
            output.setCurrentIndex(3)  # página Cinza
            seen["visible_gray"] = visible()
            seen["gray_shown"] = all(not page[1].isHidden() for page in dialog.param_pages if page[3] == 3)
            dialog.reject()

        failures = self.drive_dialog(mixer)
        self.window.run(self.effect_command("channel_mixer"))
        self.assertFalse(failures, failures)
        self.assertEqual(seen["pages"], 16)
        self.assertEqual(seen["visible_red"], 4)
        self.assertEqual(seen["visible_gray"], 4)
        self.assertTrue(seen["gray_shown"])

        before = self.pixels()

        def kernel(dialog):
            grid = dialog.kernel_grid
            seen["cells"] = grid.count()
            center = grid.itemAtPosition(2, 2).widget()
            seen["center"] = center.value()
            grid.itemAtPosition(2, 3).widget().setValue(7)  # linha 2, coluna 3: k13
            center.setValue(0)
            QTest.qWait(120)
            values = self.engine.state()["effect"]["values"]
            seen["weights"] = (values["k12"], values["k13"])
            seen["preview"] = self.pixels()
            dialog.reject()

        failures = self.drive_dialog(kernel)
        self.window.run(self.effect_command("custom"))
        self.assertFalse(failures, failures)
        self.assertEqual(seen["cells"], 25)
        self.assertEqual(seen["center"], 1)
        self.assertEqual(seen["weights"], (0, 7))  # a grade escreve nos parâmetros certos
        self.assertEqual(before, self.pixels())  # Cancelar restaura

    def test_layer_style_dialog_preview_cancel_commit_and_bake(self):
        """Leva 5a: prévia ao vivo, Cancelar volta, OK grava um estado; selo fx; rasterizar."""
        from ui.components.studio import layer_badges

        before = self.pixels()
        history = list(self.engine.state()["doc"]["history"])
        seen = {}

        def cancel(dialog):
            QTest.qWait(120)  # a prévia junta as mudanças por alguns milissegundos
            seen["preview"] = self.pixels()[:4]
            seen["checked"] = dialog.style()["effects"]["color_overlay"]["enabled"]
            dialog.reject()

        failures = self.drive_dialog(cancel)
        self.window.actions["layer_style.color_overlay"].trigger()
        self.assertFalse(failures, failures)
        self.assertTrue(seen["checked"])
        self.assertEqual(seen["preview"], bytes([255, 0, 0, 255]))
        self.assertEqual(before, self.pixels())
        self.assertEqual(history, self.engine.state()["doc"]["history"])
        self.assertFalse(self.engine.state()["doc"]["layers"][0]["style"])

        def commit(dialog):
            dialog.select("color_overlay")
            dialog.set_value("color_overlay", "opacity", 0.5)  # liga o efeito também
            dialog.accept()

        failures = self.drive_dialog(commit)
        self.window.actions["layer_style.edit"].trigger()
        self.assertFalse(failures, failures)
        doc = self.engine.state()["doc"]
        self.assertEqual(doc["history"][-1], "Estilo de camada")
        self.assertEqual(len(doc["history"]), len(history) + 1)
        self.assertTrue(doc["layers"][0]["style"])
        self.assertIn(" · fx", layer_badges(doc["layers"][0]))
        styled = self.pixels()
        self.assertEqual(styled[:3], bytes([255, 128, 128]))
        style, has_style = self.engine.layer_style(0)
        self.assertTrue(has_style)
        self.assertAlmostEqual(style["effects"]["color_overlay"]["opacity"], 0.5, places=5)

        self.window.actions["layer_style.bake"].trigger()
        doc = self.engine.state()["doc"]
        self.assertEqual(doc["history"][-1], "Rasterizar estilo de camada")
        self.assertFalse(doc["layers"][0]["style"])
        self.assertEqual(styled, self.pixels())
        self.window.run(CMD["UNDO"])
        self.window.run(CMD["UNDO"])
        self.assertEqual(before, self.pixels())

    def test_layer_style_dialog_controls(self):
        """Faixas de Mesclar por luminosidade não se cruzam; padrões e desligar todos."""
        from ui.dialogs.layer_style import LayerStyleDialog

        defaults = self.engine.style_defaults()
        changes = []
        dialog = LayerStyleDialog(self.window, defaults, defaults, self.engine.state()["blends"],
                                  on_change=changes.append)
        try:
            dialog.set_value(None, "blend_if01", 40)
            dialog.set_value(None, "blend_if00", 90)  # o primeiro passou do segundo: os dois vão a 90
            self.assertEqual(dialog.style()["blend_if"][0][:2], [90, 90])
            dialog.set_value("stroke", "size", 9.0)
            self.assertTrue(dialog.style()["effects"]["stroke"]["enabled"])
            dialog.select("stroke")
            dialog.reset_current()
            self.assertEqual(dialog.style()["effects"]["stroke"]["size"], defaults["effects"]["stroke"]["size"])
            self.assertTrue(dialog.style()["effects"]["stroke"]["enabled"])  # padrões não desligam
            dialog.clear_all()
            style = dialog.style()
            self.assertFalse(any(fx["enabled"] for fx in style["effects"].values()))
            self.assertEqual(style["blend_if"], [[0, 0, 255, 255], [0, 0, 255, 255]])
            dialog.flush()
            self.assertTrue(changes)
            self.assertEqual(changes[-1], style)
            self.engine.set_layer_style(0, changes[-1])  # tudo neutro: nada a gravar
            self.assertFalse(self.engine.state()["doc"]["layers"][0]["style"])
        finally:
            dialog.deleteLater()

    def test_content_aware_fill_and_scale_menus(self):
        """Leva 5b: preencher a seleção pelo entorno e escalar o conteúdo pelo diálogo."""
        actions = self.window.actions
        self.window.refresh()
        self.assertFalse(actions["edit.content_fill"].isEnabled())  # sem seleção
        self.engine.call("command", CMD["SELECT_ALL"])
        self.window.refresh()
        self.assertTrue(actions["edit.content_fill"].isEnabled())
        actions["edit.content_fill"].trigger()  # tudo selecionado: não há origem, nada muda
        self.assertNotEqual(self.engine.state()["doc"]["history"][-1], "Preencher sensível ao conteúdo")
        self.engine.call("command", CMD["DESELECT"])
        self.window.refresh()

        bounds = self.engine.layer_content_bounds(0)
        self.assertEqual(bounds, (0, 0, 128, 96))
        seen = {}

        def scale(dialog):
            seen["max"] = dialog.width.maximum()
            seen["protect"] = dialog.protect.isEnabled()
            dialog.width.setValue(100)
            dialog.accept()

        failures = self.drive_dialog(scale)
        actions["edit.content_scale"].trigger()
        self.assertFalse(failures, failures)
        self.assertEqual(seen, {"max": 256, "protect": False})
        doc = self.engine.state()["doc"]
        self.assertEqual(doc["history"][-1], "Escala sensível ao conteúdo")
        self.assertEqual(self.engine.layer_content_bounds(0), (14, 0, 100, 96))

    def test_refine_selection_dialog_preview_and_commit(self):
        """Leva 5c: prévia muda a seleção e a vista da tela; Cancelar volta; OK grava um estado."""
        mask = bytearray(128 * 96)
        for y in range(20, 76):
            mask[y * 128 + 24:y * 128 + 104] = b"\xff" * 80
        self.assertTrue(self.engine.set_selection_mask(mask, 128, 96))
        self.window.refresh()
        history = list(self.engine.state()["doc"]["history"])
        before = self.pixels()
        seen = {}

        def cancel(dialog):
            dialog.view.setCurrentIndex(2)  # sobre preto
            dialog.set_value("shift", -20)
            QTest.qWait(150)
            seen["dark"] = self.pixels()[:4]  # canto: fora da seleção contraída
            dialog.reject()

        failures = self.drive_dialog(cancel)
        self.window.actions["selection.refine"].trigger()
        self.assertFalse(failures, failures)
        self.assertEqual(seen["dark"], bytes([0, 0, 0, 255]))
        self.assertEqual(before, self.pixels())
        self.assertEqual(history, self.engine.state()["doc"]["history"])

        def commit(dialog):
            dialog.set_value("shift", -20)
            dialog.output.setCurrentIndex(1)  # máscara de camada
            dialog.accept()

        failures = self.drive_dialog(commit)
        self.window.actions["selection.refine"].trigger()
        self.assertFalse(failures, failures)
        doc = self.engine.state()["doc"]
        self.assertEqual(doc["history"][-1], "Refinar seleção")
        self.assertEqual(len(doc["history"]), len(history) + 1)
        self.assertTrue(doc["layers"][0]["mask"])
        self.assertFalse(doc["selection"])

    def test_liquify_dialog_cancel_reset_and_commit(self):
        """Leva 5d: o traço deforma só a prévia; Cancelar não grava; Reconstruir tudo volta; Aplicar grava um estado."""
        square = bytearray(b"\xff\xff\xff\xff" * (128 * 96))
        for y in range(36, 60):
            for x in range(52, 76):
                square[(y * 128 + x) * 4:(y * 128 + x) * 4 + 3] = b"\x00\x00\x00"
        self.assertTrue(self.engine.insert_image(bytes(square), 128, 96, 0, 0, "Quadrado"))
        self.window.refresh()
        action = self.window.actions["filter.liquify"]
        self.assertTrue(action.isEnabled())
        self.assertIn(action, self.window.editor_menu.menus["Filtro"].actions())
        history = list(self.engine.state()["doc"]["history"])
        before = self.pixels()
        seen = {}

        def at(view, x, y):  # ponto da prévia → posição no widget
            return QPoint(round(view.offset.x() + x * view.scale), round(view.offset.y() + y * view.scale))

        def drag(view, points):
            QTest.mousePress(view, Qt.MouseButton.LeftButton, pos=at(view, *points[0]))
            for point in points[1:]:
                QTest.mouseMove(view, at(view, *point))
            QTest.mouseRelease(view, Qt.MouseButton.LeftButton, pos=at(view, *points[-1]))

        def cancel(dialog):
            view = dialog.view
            seen["area"] = view.area
            original = view.image.copy()
            self.assertFalse(dialog.reset_button.isEnabled())
            dialog.set_tool("push")
            dialog.set_value("size", 40)
            drag(view, [(76, 48), (84, 48), (92, 48), (100, 48)])
            seen["modified"] = dialog.modified and view.image != original
            seen["document_untouched"] = self.pixels() == before  # só a prévia muda
            dialog.reset_button.click()
            seen["reset"] = view.image == original and not dialog.modified
            dialog.step_size(1)
            seen["size"] = dialog.brush()["size"]
            dialog.reject()

        failures = self.drive_dialog(cancel)
        action.trigger()
        self.assertFalse(failures, failures)
        self.assertEqual(seen["area"], (0, 0, 128, 96))
        self.assertTrue(seen["modified"])
        self.assertTrue(seen["document_untouched"])
        self.assertTrue(seen["reset"])
        self.assertEqual(seen["size"], 46)  # ] aumenta 15 %
        self.assertEqual(before, self.pixels())
        self.assertEqual(history, self.engine.state()["doc"]["history"])

        def commit(dialog):
            seen["remembered"] = (dialog.tool(), dialog.brush()["size"])
            dialog.set_tool("bloat")
            dialog.set_value("size", 40)
            dialog.set_value("pressure", 100)
            view = dialog.view
            QTest.mousePress(view, Qt.MouseButton.LeftButton, pos=at(view, 64, 48))
            QTest.qWait(200)  # inflar continua com o botão parado
            QTest.mouseRelease(view, Qt.MouseButton.LeftButton, pos=at(view, 64, 48))
            dialog.accept()

        failures = self.drive_dialog(commit)
        action.trigger()
        self.assertFalse(failures, failures)
        self.assertEqual(seen["remembered"], ("push", 46))
        doc = self.engine.state()["doc"]
        self.assertEqual(doc["history"][-1], "Liquefazer")
        self.assertEqual(len(doc["history"]), len(history) + 1)
        after = self.pixels()
        edge = (48 * 128 + 50) * 4  # fora do quadrado, dentro do pincel: o preto chegou
        self.assertEqual(before[edge:edge + 3], b"\xff\xff\xff")
        self.assertEqual(after[edge:edge + 3], b"\x00\x00\x00")
        self.assertEqual(after[:4], before[:4])  # canto, longe do pincel
        self.engine.call("command", CMD["UNDO"])
        self.assertEqual(before, self.pixels())

        self.engine.call("layer", 1, LAYER_LOCKED, 1.0, "")
        self.window.refresh()
        self.assertFalse(action.isEnabled())

    def test_shape_tool_makes_shape_layers(self):
        """Leva 5e: no modo Forma o retângulo vira camada de forma; o polígono também; Pixels pinta."""
        options = self.window.options
        self.window.choose_tool(TOOL_SHAPE_RECT)
        self.window.refresh()
        APP.processEvents()
        self.assertIn("shape_vector", options.controls)
        self.assertEqual(options.controls["shape_vector"][0].currentIndex(), 1)  # Forma por padrão
        self.assertNotIn("new_layer", options.controls)  # a forma sempre ganha camada
        d = self.engine.state()["doc"]
        canvas = self.window.canvas

        def at(x, y):
            return QPoint(round(d["x"] + 20 + x * d["zoom"]), round(d["y"] + 20 + y * d["zoom"]))

        def drag(a, b):
            QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=at(*a))
            QTest.mouseMove(canvas, at((a[0] + b[0]) / 2, (a[1] + b[1]) / 2))
            QTest.mouseMove(canvas, at(*b))
            QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=at(*b))

        drag((20, 20), (60, 50))
        doc = self.engine.state()["doc"]
        self.assertEqual(len(doc["layers"]), 2)
        layer = doc["layers"][1]
        self.assertEqual((layer["kind"], layer["shape"], layer["name"]), (3, 1, "Retângulo"))
        self.assertEqual(doc["history"][-1], "Retângulo")
        pixels = self.pixels()
        inside, outside = (35 * 128 + 40) * 4, (35 * 128 + 70) * 4
        self.assertEqual(pixels[inside:inside + 3], b"\x00\x00\x00")
        self.assertEqual(pixels[outside:outside + 3], b"\xff\xff\xff")
        path = self.engine.layer_path(1)
        self.assertEqual(path[:4], [0.0, 1.0, 1.0, 4.0])  # um subcaminho fechado de quatro pontos

        self.window.choose_tool(TOOL_SHAPE_POLYGON)
        self.window.refresh()
        APP.processEvents()
        self.assertIn("sides", options.controls)
        drag((100, 40), (100, 20))
        doc = self.engine.state()["doc"]
        self.assertEqual((len(doc["layers"]), doc["layers"][2]["shape"]), (3, 1))
        self.assertEqual(len(self.engine.layer_path(2)), 2 + 2 + 5 * 6)  # cinco lados

        self.window.set_setting("shape_vector", 0.0)  # Pixels
        APP.processEvents()
        self.assertIn("new_layer", options.controls)
        self.window.choose_tool(TOOL_SHAPE_RECT)
        drag((5, 70), (15, 80))
        doc = self.engine.state()["doc"]
        self.assertEqual(len(doc["layers"]), 4)
        self.assertEqual(doc["layers"][3]["shape"], 0)

    def test_pen_shape_direct_selection_and_transform(self):
        """Leva 5e (0.15): caneta no modo Forma, seleção direta nos pontos e Ctrl+T na forma."""
        options, canvas = self.window.options, self.window.canvas
        self.window.choose_tool(TOOL_PEN)
        self.window.set_setting("pen_shape", 1.0)
        APP.processEvents()
        self.assertIn("pen_shape", options.controls)
        self.assertNotIn("selection", options.controls)  # modos de seleção não valem para a forma
        d = self.engine.state()["doc"]

        def at(x, y):
            return QPoint(round(d["x"] + 20 + x * d["zoom"]), round(d["y"] + 20 + y * d["zoom"]))

        for x, y in ((20, 20), (60, 20), (60, 50), (20, 20)):
            QTest.mouseClick(canvas, Qt.MouseButton.LeftButton, pos=at(x, y))
        doc = self.engine.state()["doc"]
        self.assertEqual((len(doc["layers"]), doc["layers"][1]["shape"], doc["history"][-1]), (2, 1, "Nova forma"))
        self.assertEqual(self.engine.layer_path(1)[:4], [0.0, 1.0, 1.0, 3.0])

        self.window.choose_tool(TOOL_DIRECT_SELECT)
        APP.processEvents()
        kinds = [overlay["kind"] for overlay in self.engine.state()["overlays"]]
        self.assertEqual(kinds, [6, 7])  # contorno e âncoras
        self.drag_on_canvas(60, 50, 70, 60)
        path = self.engine.layer_path(1)
        self.assertEqual(path[4 + 2 * 6:4 + 2 * 6 + 2], [70.0, 60.0])
        self.assertEqual(self.engine.state()["doc"]["history"][-1], "Editar ponto")
        self.assertIn(7, [overlay["kind"] for overlay in self.engine.state()["overlays"]])
        canvas.setFocus()
        QTest.keyClick(canvas, Qt.Key.Key_Delete)  # apaga o ponto escolhido
        self.assertEqual(self.engine.layer_path(1)[3], 2.0)
        self.engine.call("command", CMD["UNDO"])
        self.window.refresh()
        self.assertEqual(self.engine.layer_path(1)[3], 3.0)

        transform = canvas.transform
        self.assertTrue(transform.begin())
        self.assertEqual(transform.target, "shape")
        self.assertEqual((transform.width, transform.height), (50.0, 40.0))
        transform.sx = transform.sy = 2.0
        transform.render_preview()
        self.assertTrue(transform.valid)
        transform.commit()
        doc = self.engine.state()["doc"]
        self.assertEqual(doc["history"][-1], "Transformar forma")
        self.assertEqual(self.engine.layer_path_bounds(1), (-5.0, 0.0, 95.0, 80.0))

    def test_effect_catalog_builds_menus(self):
        catalog = self.engine.catalog()
        self.assertGreaterEqual(len(catalog), 80)
        menus = self.window.editor_menu.menus
        self.assertIn("Filtro/Vídeo", menus)
        stylize = [a.text() for a in menus["Filtro/Estilização"].actions() if not a.isSeparator()]
        self.assertIn("Vento...", stylize)
        self.assertIn("Cores NTSC", [a.text() for a in menus["Filtro/Vídeo"].actions()])
        menus = self.window.editor_menu.menus
        adjustments = [a.text() for a in menus["Imagem/Ajustes"].actions() if not a.isSeparator()]
        self.assertIn("Curvas...", adjustments)
        self.assertIn("Filtro/Desfoque", menus)
        blur = [a.text() for a in menus["Filtro/Desfoque"].actions()]
        self.assertIn("Desfoque de movimento...", blur)

    def test_text_on_canvas(self):
        """Ficha 27: T escreve na tela; clicar no texto o edita no lugar; Esc descarta; outra ferramenta sai."""
        text, canvas = self.window.canvas.text, self.window.canvas
        d = self.engine.state()["doc"]

        def click(x, y):
            QTest.mouseClick(canvas, Qt.MouseButton.LeftButton,
                             pos=QPoint(round(d["x"] + 20 + x * d["zoom"]), round(d["y"] + 20 + y * d["zoom"])))

        self.window.registry.actions["layer.text"].trigger()
        self.assertTrue(text.armed and text.bar.isVisible())
        self.assertTrue(self.window.registry.actions["layer.text"].isChecked())
        history = len(self.engine.state()["doc"]["history"])
        click(20, 30)
        self.assertTrue(text.editor.isVisible())
        self.assertIsNone(canvas.override)  # texto novo: nada a esconder
        text.size.setValue(18)  # a barra muda o texto aberto
        self.assertEqual(text.session["spec"]["size"], 18)
        QTest.keyClicks(text.editor, "Ol")  # QTest.keyClicks derruba o processo com acentos; o campo não
        text.editor.insertPlainText("á")
        QTest.keyClick(text.editor, Qt.Key.Key_Return, Qt.KeyboardModifier.ControlModifier)
        doc = self.engine.state()["doc"]
        self.assertEqual((len(doc["layers"]), doc["history"][-1]), (2, "Inserir texto"))
        layer = doc["layers"][1]
        self.assertEqual((layer["x"], layer["y"]), (16, 26))  # o texto começa no clique
        self.assertEqual(self.engine.layer_source(1)["text"], "Olá")
        self.assertEqual(self.engine.layer_source(1)["size"], 18)
        self.assertFalse(text.editor.isVisible())
        self.assertTrue(text.armed)  # o modo continua para o próximo texto

        click(22, 32)  # dentro do texto: edita no lugar
        self.assertEqual((text.session["index"], text.editor.toPlainText()), (1, "Olá"))
        self.assertIsNotNone(canvas.override)  # a tela mostra a composição sem o texto antigo
        text.editor.selectAll()
        QTest.keyClicks(text.editor, "Oi")
        text.commit()
        doc = self.engine.state()["doc"]
        self.assertEqual((len(doc["layers"]), doc["history"][-1]), (2, "Editar texto"))
        self.assertEqual(self.engine.layer_source(1)["text"], "Oi")
        self.assertIsNone(canvas.override)

        click(22, 32)
        QTest.keyClicks(text.editor, " descartado")
        QTest.keyClick(text.editor, Qt.Key.Key_Escape)
        self.assertIsNone(text.session)
        self.assertEqual(self.engine.layer_source(1)["text"], "Oi")
        self.assertEqual(len(self.engine.state()["doc"]["history"]), history + 2)

        click(60, 60)  # clique fora com o campo vazio: nada a gravar
        text.commit()
        self.assertEqual(len(self.engine.state()["doc"]["layers"]), 2)
        self.window.choose_tool(TOOL_PEN)
        self.assertFalse(text.armed or text.bar.isVisible())
        self.assertFalse(self.window.registry.actions["layer.text"].isChecked())

    def test_text_layer_is_editable_and_saved(self):
        from ui.features.text import put_text

        spec = {"kind": "text", "text": "OpenPix Studio", "family": "Segoe UI", "size": 24,
                "bold": True, "italic": False, "color": "#ff0000", "align": 0}
        self.assertTrue(put_text(self.window, spec))
        doc = self.engine.state()["doc"]
        layer = doc["layers"][doc["active"]]
        self.assertTrue(layer["generated"])
        self.assertEqual(self.engine.layer_source(doc["active"])["text"], "OpenPix Studio")
        spec["text"] = "Editado"
        self.assertTrue(put_text(self.window, spec, doc["active"], (layer["x"], layer["y"])))
        self.assertEqual(self.engine.layer_source(doc["active"])["text"], "Editado")
        history = self.engine.state()["doc"]["history"]
        self.assertEqual(history[-2:], ["Inserir texto", "Editar texto"])
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            path = str(Path(directory) / "texto.opx")
            self.assertEqual(self.engine.call("save", path, 0), 1)
            self.engine.call("close", 0, 1)
            self.assertEqual(self.engine.call("open", path), 1)
            reopened = self.engine.state()["doc"]
            self.assertEqual(self.engine.layer_source(reopened["active"])["text"], "Editado")

    def test_mask_and_selection_actions(self):
        self.window.run(CMD["LAYER_NEW"])
        self.window.run(CMD["SELECT_ALL"])
        self.window.actions["mask.from_selection"].trigger()
        doc = self.engine.state()["doc"]
        self.assertTrue(doc["layers"][doc["active"]]["mask"])
        self.window.actions["mask.invert"].trigger()
        self.assertEqual(self.engine.state()["doc"]["history"][-1], "Inverter máscara de camada")
        self.assertEqual(self.engine.call("selection_modify", 2, 4.0), 1)
        self.assertEqual(self.engine.state()["doc"]["history"][-1], "Contrair seleção")

    def test_selection_cache_across_documents(self):
        self.window.run(CMD["SELECT_ALL"])
        self.assertFalse(self.window.canvas.outline.isEmpty())
        self.engine.call("new", 128, 96, 0)
        self.window.refresh()
        self.assertTrue(self.window.canvas.outline.isEmpty())
        self.window.activate(0)
        self.assertFalse(self.window.canvas.outline.isEmpty())
        self.window.run(CMD["DESELECT"])
        self.assertTrue(self.window.canvas.outline.isEmpty())

    def test_layout_controls_remain_accessible(self):
        for size in [(640, 480), (800, 500), (1000, 700), (1440, 900), (2560, 1440)]:
            with self.subTest(size=size):
                self.window.resize(*size)
                APP.processEvents()
                self.assertEqual(self.window.size().toTuple(), size)
                self.assertGreater(self.window.layers.viewport().height(), 30)
                for button, _ in self.window.layer_actions:
                    p = button.mapTo(self.window, QPoint(0, 0))
                    self.assertTrue(self.window.rect().contains(p))
                    self.assertTrue(
                        self.window.rect().contains(
                            p + QPoint(button.width() - 1, button.height() - 1)
                        )
                    )
                for spin in self.window.findChildren(QSpinBox):
                    if spin.isVisible():
                        self.assertGreater(spin.findChild(QLineEdit).width(), 25)
        self.window.set_theme(True)
        self.window.toggle_dock()
        APP.processEvents()
        self.assertTrue(self.window.dock.isHidden())
        self.window.reset_workspace()
        self.assertFalse(self.window.dock.isHidden())

    def test_native_image_export_then_project_save_keeps_source(self):
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            source = str(Path(directory) / "original.png")
            self.assertEqual(self.engine.call("save", source, 1), 1)
            original = Path(source).read_bytes()
            self.window.open_files([source])
            project = str(Path(directory) / "projeto.opx")
            with patch.object(
                QFileDialog,
                "getSaveFileName",
                return_value=(project, "Projeto OpenPix Studio (*.opx)"),
            ):
                self.assertTrue(self.window.save_document())
            self.assertEqual(original, Path(source).read_bytes())
            self.assertTrue(Path(project).exists())

    def drag_on_canvas(self, x0, y0, x1, y1):
        d = self.engine.state()["doc"]
        point = lambda x, y: QPoint(round(d["x"] + 20 + x * d["zoom"]), round(d["y"] + 20 + y * d["zoom"]))
        canvas = self.window.canvas
        QTest.mousePress(canvas, Qt.MouseButton.LeftButton, pos=point(x0, y0))
        QTest.mouseMove(canvas, point((x0 + x1) / 2, (y0 + y1) / 2))
        QTest.mouseMove(canvas, point(x1, y1))
        QTest.mouseRelease(canvas, Qt.MouseButton.LeftButton, pos=point(x1, y1))

    def test_tool_groups_flyout_and_new_tools(self):
        palette = self.window.toolbox
        shown = {index for button in palette.group_buttons for index in button.members}
        self.assertEqual(shown, set(range(len(TOOLS))))  # nenhuma ferramenta do motor fica de fora
        self.assertIn("Texto", palette.extra_buttons)
        marquee = palette.button_for(1)
        self.assertEqual(marquee.members, (1, 2))
        self.assertIsNotNone(marquee.group_menu)  # tem setinha
        self.assertIsNone(palette.button_for(0).group_menu)  # Mover está sozinho
        ellipse = next(a for a in marquee.group_menu.actions() if a.data() == 2)
        ellipse.trigger()
        APP.processEvents()
        self.assertEqual(self.engine.state()["tool"], 2)
        self.assertEqual(marquee.current, 2)
        self.assertTrue(marquee.isChecked())
        self.window.choose_tool(7)
        self.assertFalse(marquee.isChecked())
        marquee.click()  # o botão repete a última ferramenta escolhida no grupo
        self.assertEqual(self.engine.state()["tool"], 2)

        layers = len(self.engine.state()["doc"]["layers"])
        self.window.choose_tool(TOOL_SHAPE_RECT)
        self.assertIn("shape_opacity", self.window.options.controls)
        self.assertNotIn("new_layer", self.window.options.controls)  # modo Forma: a forma ganha camada própria
        self.assertEqual(palette.button_for(TOOL_SHAPE_LINE).current, TOOL_SHAPE_RECT)
        self.drag_on_canvas(30, 30, 70, 60)
        state = self.engine.state()
        self.assertEqual(len(state["doc"]["layers"]), layers + 1)
        self.assertEqual(state["doc"]["layers"][state["doc"]["active"]]["name"], "Retângulo")
        self.window.choose_tool(TOOL_SHAPE_LINE)
        self.assertIn("line_width", self.window.options.controls)
        self.window.set_setting("line_width", 6)
        self.assertEqual(self.engine.state()["settings"]["line_width"], 6)

        self.window.choose_tool(TOOL_PEN)
        history = len(self.engine.state()["doc"]["history"])
        for x, y in ((20, 20), (90, 20), (90, 70)):
            self.drag_on_canvas(x, y, x, y)
        QTest.keyClick(self.window.canvas, Qt.Key.Key_Return)
        self.assertEqual(len(self.engine.state()["doc"]["history"]), history + 1)
        self.assertFalse(self.window.canvas.outline.isEmpty())

    def test_command_palette_runs_menu_action(self):
        self.window.actions["view.command_palette"].trigger()
        palette = self.window.command_palette
        self.assertTrue(palette.isVisible())
        QTest.keyClicks(palette.query, "nova camada")
        self.assertEqual(palette.list.currentItem().text(), "Nova camada")
        layers = len(self.engine.state()["doc"]["layers"])
        QTest.keyClick(palette.query, Qt.Key.Key_Return)
        QTest.qWait(20)
        self.assertFalse(palette.isVisible())
        self.assertEqual(len(self.engine.state()["doc"]["layers"]), layers + 1)
        palette.open_over(self.window)
        QTest.keyClicks(palette.query, "selecao")  # sem acento encontra "Seleção"
        self.assertTrue(palette.list.currentItem().flags() & Qt.ItemFlag.ItemIsEnabled)
        QTest.keyClick(palette.query, Qt.Key.Key_Escape)
        self.assertFalse(palette.isVisible())

    def test_new_document_dialog_units_and_creation(self):
        from ui.dialogs.document import NewDocumentDialog

        dialog = NewDocumentDialog(self.window, width=1000, height=500, ppi=72)
        dialog.show_category("Impressão")
        a4 = next(card for card in dialog.cards if card.preset[0] == "A4")
        a4.click()
        self.assertEqual((dialog.width_px, dialog.height_px, dialog.ppi), (2480, 3508, 300))
        self.assertTrue(a4.isChecked())
        dialog.unit_box.setCurrentIndex(1)  # centímetros
        self.assertAlmostEqual(dialog.width_field.value(), 21.0, delta=0.05)
        dialog.ppi_field.setValue(150)  # em cm o tamanho físico se mantém
        self.assertEqual((dialog.width_px, dialog.height_px), (1240, 1754))
        self.assertFalse(a4.isChecked())
        dialog.landscape.click()
        self.assertEqual((dialog.width_px, dialog.height_px), (1754, 1240))
        dialog.name.setText("  Cartaz de verão ")
        dialog.background_group.button(2).click()  # transparente
        spec = dialog.spec()
        self.assertEqual(spec["background"][3], 0)
        self.assertEqual(spec["name"], "Cartaz de verão")
        with patch("ui.window.new_document_dialog", return_value=spec):
            self.assertTrue(self.window.new_document())
        state = self.engine.state()
        self.assertEqual(state["sessions"][state["active"]]["name"], "Cartaz de verão")
        self.assertEqual((state["doc"]["w"], state["doc"]["h"], state["doc"]["ppi"]), (1754, 1240, 150))
        self.assertEqual(self.window._recent_sizes()[0], (1754, 1240, 150))
        recent = NewDocumentDialog(self.window, recent=self.window._recent_sizes())
        self.assertEqual(recent.cards[0].preset[1:], (1754, 1240, 150))

    def test_export_dialog_options_estimate_and_file(self):
        from PySide6.QtGui import QImageReader
        from ui.dialogs.export import ExportDialog

        document = self.engine.state()["doc"]  # 128 × 96
        dialog = ExportDialog(self.window, self.engine, document, quality=70)
        dialog.format_group.button(FORMAT_JPEG).click()
        self.assertTrue(dialog.quality_box.isVisibleTo(dialog))
        self.assertFalse(dialog.transparent.isVisibleTo(dialog))
        dialog.scale.setCurrentIndex(1)
        dialog._scale_picked(1)  # 50%
        options = dialog.options()
        self.assertEqual((options["width"], options["height"], options["quality"]), (64, 48, 70))
        self.assertFalse(options["transparent"])
        dialog._estimate()
        self.assertGreater(dialog.estimated, 0)
        dialog.width_field.setValue(100)  # a altura acompanha a proporção
        self.assertEqual(dialog.height_field.value(), 75)
        self.assertEqual(dialog.scale.currentText(), "Personalizada")
        options = dialog.options()
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            target = str(Path(directory) / "saída")
            with patch("ui.window.export_dialog", return_value=options), \
                    patch.object(QFileDialog, "getSaveFileName", return_value=(target, "JPG (*.jpg *.jpeg)")):
                self.assertTrue(self.window.export_document())
            written = Path(target + ".jpg")
            self.assertTrue(written.exists())
            self.assertEqual(QImageReader(str(written)).size().toTuple(), (100, 75))
        self.assertEqual(self.engine.state()["export"]["jpeg_quality"], 70)
        self.assertFalse(dialog.estimate_timer.isActive())  # fechado/oculto não agenda estimativas
        dialog.deleteLater()

    def test_export_psd_keeps_layers_and_reopens(self):
        from ui.dialogs.export import ExportDialog
        from ui.native import EXPORT_FORMATS, FORMAT_PSD

        self.assertEqual(EXPORT_FORMATS[FORMAT_PSD], ("PSD", ("psd",)))
        self.window.run(CMD["LAYER_NEW"])
        self.window.run(CMD["FILL_FG"])
        layers = len(self.engine.state()["doc"]["layers"])
        self.assertEqual(layers, 2)
        document = self.engine.state()["doc"]
        dialog = ExportDialog(self.window, self.engine, document)
        dialog.format_group.button(FORMAT_PSD).click()
        self.assertFalse(dialog.quality_box.isVisibleTo(dialog))
        self.assertFalse(dialog.transparent.isVisibleTo(dialog))  # o PSD guarda a transparência nas camadas
        self.assertIn("com camadas", dialog.format_note.text())
        dialog.transparent.setChecked(False)
        options = dialog.options()
        self.assertTrue(options["transparent"])
        dialog._estimate()
        self.assertGreater(dialog.estimated, 0)
        dialog.deleteLater()
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            target = str(Path(directory) / "camadas")
            with patch("ui.window.export_dialog", return_value=options), \
                    patch.object(QFileDialog, "getSaveFileName", return_value=(target, "PSD (*.psd)")):
                self.assertTrue(self.window.export_document())
            written = Path(target + ".psd")
            self.assertTrue(written.exists())
            self.assertEqual(written.read_bytes()[:4], b"8BPS")
            before = len(self.engine.state()["sessions"])
            self.window.open_files([str(written)])
            state = self.engine.state()
            self.assertEqual(len(state["sessions"]), before + 1)
            self.assertEqual(len(state["doc"]["layers"]), layers)
            self.assertIn("camadas", state["status"])

    def test_export_dialog_sixteen_bits(self):
        """Profundidade: só em PNG, TIFF e PSD; 16 bits gravam v·257 e reabrir avisa a redução."""
        from PySide6.QtGui import QImage
        from ui.dialogs.export import ExportDialog
        from ui.native import FORMAT_BMP, FORMAT_PNG, FORMAT_PSD, FORMAT_TGA, FORMAT_TIFF

        document = self.engine.state()["doc"]
        dialog = ExportDialog(self.window, self.engine, document)
        self.assertTrue(dialog.depth_box.isVisibleTo(dialog))  # PNG é o formato inicial
        dialog.depth.setCurrentIndex(1)
        self.assertEqual(dialog.options()["depth"], 16)
        self.assertIn("16 bits", dialog.format_note.text())
        dialog._estimate()
        wide = dialog.estimated
        for fmt, visible in ((FORMAT_JPEG, False), (FORMAT_BMP, False), (FORMAT_TGA, False),
                             (FORMAT_TIFF, True), (FORMAT_PSD, True)):
            dialog.format_group.button(fmt).click()
            self.assertEqual(dialog.depth_box.isVisibleTo(dialog), visible, fmt)
            self.assertEqual(dialog.options()["depth"], 16 if visible else 8, fmt)
        dialog.format_group.button(FORMAT_TIFF).click()
        dialog._estimate()
        tiff16 = dialog.estimated
        dialog.depth.setCurrentIndex(0)
        dialog._estimate()
        self.assertAlmostEqual(tiff16 - dialog.estimated, document["w"] * document["h"] * 4, delta=1)
        self.assertGreater(wide, 0)
        dialog.format_group.button(FORMAT_PNG).click()
        dialog.depth.setCurrentIndex(1)
        options = dialog.options()
        dialog.deleteLater()
        reference = self.pixels()
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            target = str(Path(directory) / "dezesseis")
            with patch("ui.window.export_dialog", return_value=options), \
                    patch.object(QFileDialog, "getSaveFileName", return_value=(target, "PNG (*.png)")):
                self.assertTrue(self.window.export_document())
            written = Path(target + ".png")
            self.assertEqual(written.read_bytes()[24:26], b"\x10\x06")  # IHDR: 16 bits, RGBA
            image = QImage(str(written))
            self.assertEqual(image.depth(), 64)
            self.window.open_files([str(written)])
            state = self.engine.state()
            self.assertIn("16 bits por canal convertidos para 8", state["status"])
            self.assertEqual(self.pixels(), reference)

    def test_open_png_with_icc_profile_converts_to_srgb(self):
        """Ficha 30: PNG gravado pelo Qt em Adobe RGB abre convertido, com a nota na barra de status."""
        from PySide6.QtGui import QColor, QColorSpace, QImage

        colors = [(85, 170, 51), (255, 0, 0), (128, 128, 128), (10, 20, 30)]
        image = QImage(len(colors), 1, QImage.Format.Format_RGBA8888)
        for x, c in enumerate(colors):
            image.setPixelColor(x, 0, QColor(*c))
        image.setColorSpace(QColorSpace(QColorSpace.NamedColorSpace.AdobeRgb))
        reference = image.convertedToColorSpace(QColorSpace(QColorSpace.NamedColorSpace.SRgb))
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            path = Path(directory) / "adobe.png"
            self.assertTrue(image.save(str(path)))
            self.window.open_files([str(path)])
            state = self.engine.state()
            self.assertEqual(state["doc"]["w"], len(colors))
            self.assertIn("convertido para sRGB", state["status"])
            pixels = self.pixels()
            for x in range(len(colors)):
                ours = pixels[x * 4:x * 4 + 3]
                theirs = reference.pixelColor(x, 0)
                for a, b in zip(ours, (theirs.red(), theirs.green(), theirs.blue())):
                    self.assertLessEqual(abs(a - b), 2, (x, tuple(ours), theirs.getRgb()))
            self.assertNotEqual(tuple(pixels[:3]), colors[0])  # houve conversão
            # sem perfil: entra como está
            image.setColorSpace(QColorSpace())
            plain = Path(directory) / "simples.png"
            self.assertTrue(image.save(str(plain)))
            self.window.open_files([str(plain)])
            self.assertNotIn("Perfil", self.engine.state()["status"])
            self.assertEqual(tuple(self.pixels()[:3]), colors[0])

    def test_actions_record_edit_run_and_persist(self):
        """Ficha 31: gravar comando, efeito com diálogo e tamanho da imagem; executar refaz o resultado."""
        import json

        from ui.features.actions import ActionStore, clean_steps

        store = self.window.action_store
        dialog = self.window.show_actions()
        index = store.add("Teste")
        dialog.list.setCurrentRow(index)
        dialog.toggle_record()
        self.assertTrue(self.window.recorder.active)
        self.assertEqual(dialog.record_button.text(), "Parar")
        self.assertFalse(dialog.run_button.isEnabled())  # não executa enquanto grava
        self.window.run(self.effect_command("invert"))

        def commit(effect):
            effect.findChildren(QSpinBox)[0].setValue(-40)
            effect.accept()

        failures = self.drive_dialog(commit)
        self.window.run(self.effect_command("brightness_contrast"))
        self.assertFalse(failures, failures)
        with patch("ui.window.size_dialog", return_value=(64, 48)):
            self.window.run(CMD["IMAGE_SIZE"])
        self.window.run(CMD["ZOOM_IN"])  # não muda o documento: não é gravado
        dialog.toggle_record()
        self.assertFalse(self.window.recorder.active)
        steps = store.actions[index]["steps"]
        self.assertEqual([s["id"] for s in steps], ["effect.invert", "effect.brightness_contrast", "image.resize"])
        self.assertEqual(steps[1]["params"]["brightness"], -40)
        self.assertEqual(steps[2]["params"], {"width": 64, "height": 48})
        self.assertEqual(dialog.steps.count(), 3)
        self.assertIn("Tamanho da imagem", dialog.steps.item(2).text())
        recorded = self.pixels()
        for _ in range(3):
            self.window.run(CMD["UNDO"])
        self.assertEqual(self.engine.state()["doc"]["w"], 128)
        dialog.run_current()
        self.assertEqual(self.engine.state()["doc"]["w"], 64)
        self.assertEqual(self.pixels(), recorded)

        # editar em JSON: id desconhecido não salva; válido salva
        def edit(editor):
            editor.editor.setPlainText('[{"id": "effect.nope"}]')
            editor.ok_button.click()
            self.assertIn("passo 1", editor.error.text())
            self.assertTrue(editor.isVisible())
            editor.editor.setPlainText(json.dumps(steps[:1]))
            editor.ok_button.click()

        failures = self.drive_dialog(edit)
        dialog.edit_json()
        self.assertFalse(failures, failures)
        self.assertEqual([s["id"] for s in store.actions[index]["steps"]], ["effect.invert"])
        with self.assertRaises(ValueError):
            clean_steps([{"id": "x", "extra": 1}])

        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            exported = Path(directory) / "acao.json"
            dialog.export_path(index, exported)
            again = dialog.import_path(exported)
            self.assertEqual(store.actions[again]["name"], "Teste 2")
            self.assertEqual(store.actions[again]["steps"], store.actions[index]["steps"])
            # arquivo de ações: grava e relê
            saved = ActionStore(directory)
            saved.add("Guardada", [{"id": "effect.invert", "params": {}}])
            self.assertEqual(ActionStore(directory).actions, saved.actions)
            (Path(directory) / "acoes.json").write_text("{quebrado", encoding="utf-8")
            broken = ActionStore(directory)
            self.assertEqual(broken.actions, [])
            self.assertTrue(broken.load_error)
        dialog.close()

    def test_batch_dialog_processes_folder(self):
        """Ficha 31: a ação em cada imagem da pasta, num motor à parte; erro num arquivo não para o resto."""
        from PySide6.QtGui import QColor, QImage

        from ui.features.actions import BatchDialog

        store = self.window.action_store
        index = store.add("Inverter", [{"id": "effect.invert", "params": {}}])
        history = list(self.engine.state()["doc"]["history"])
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            source, target = Path(directory) / "entrada", Path(directory) / "saída"
            source.mkdir()
            for name in ("a.png", "b.png"):
                image = QImage(8, 6, QImage.Format.Format_RGBA8888)
                image.fill(QColor(255, 255, 255))
                self.assertTrue(image.save(str(source / name)))
            (source / "c.png").write_bytes(b"isto nao e um png")
            (source / "notas.txt").write_text("ignorado", encoding="utf-8")
            batch = BatchDialog(self.window, self.window, store, index)
            batch.source.setText(str(source))
            batch.target.setText(str(source))
            self.assertIn("originais", batch.run_all())  # mesma pasta: recusa
            batch.target.setText(str(target))
            batch.suffix.setText("-inv")
            self.assertEqual(batch.run_all(), "")
            self.assertFalse(batch.running)
            out = QImage(str(target / "a-inv.png"))
            self.assertEqual(out.pixelColor(3, 3).getRgb()[:3], (0, 0, 0))
            self.assertTrue((target / "b-inv.png").exists())
            self.assertFalse((target / "c-inv.png").exists())
            log = batch.log.toPlainText()
            self.assertIn("Erro: c.png", log)
            self.assertIn("Gravada: a.png → a-inv.png", log)
            self.assertEqual(batch.summary.text(), "3 de 3 imagens: 2 gravadas, 1 com erro.")
            batch.format.setCurrentIndex(batch.format.findData("jpg"))
            self.assertEqual(batch.run_all(), "")
            self.assertTrue((target / "a-inv.jpg").exists())
            batch.close()
        self.assertEqual(self.engine.state()["doc"]["history"], history)  # a janela não mudou

    def test_smart_object_convert_transform_replace_export(self):
        """Ficha 32: converter, reduzir e voltar sem perda, substituir e exportar o conteúdo; gravar na ação."""
        from PySide6.QtGui import QColor, QImage

        from ui.components.studio import layer_badges

        w, h = 32, 24
        rgba = bytearray()
        for y in range(h):
            for x in range(w):
                rgba += bytes((250 if (x + y) % 2 else 10, x * 6, y * 7, 255))
        self.assertTrue(self.engine.insert_image(bytes(rgba), w, h, 40, 24, "Selo"))
        self.window.refresh()
        store = self.window.action_store
        index = store.add("Inteligente")
        self.window.recorder.start(index)
        actions = self.window.registry.actions
        self.assertTrue(actions["smart.convert"].isEnabled())
        self.assertFalse(actions["smart.replace"].isEnabled())

        def active():
            doc = self.engine.state()["doc"]
            return doc["layers"][doc["active"]]

        def region():
            width = self.engine.state()["doc"]["w"]
            data = self.pixels()
            return b"".join(data[((24 + y) * width + 40) * 4:((24 + y) * width + 72) * 4] for y in range(h))

        before = region()
        actions["smart.convert"].trigger()
        layer = active()
        self.assertTrue(layer["smart"])
        self.assertEqual(layer["smart_size"], [w, h])
        self.assertEqual(layer["smart_quad"], [40, 24, 72, 24, 72, 48, 40, 48])
        self.assertIn(" · inteligente", layer_badges(layer))
        self.assertEqual(self.engine.state()["doc"]["history"][-1], "Converter em objeto inteligente")
        self.assertFalse(actions["smart.convert"].isEnabled())
        self.assertTrue(actions["smart.replace"].isEnabled())
        self.assertTrue(actions["layer.rasterize"].isEnabled())
        self.assertFalse(self.window.actions[CMD["CUT"]].isEnabled())  # pixels protegidos até rasterizar
        self.assertEqual(region(), before)

        # um quarto do tamanho e de volta: gerado do original, idêntico
        self.assertTrue(self.engine.transform_quad([(40, 24), (48, 24), (48, 30), (40, 30)]))
        self.window.refresh()
        self.assertNotEqual(region(), before)
        layer = active()
        self.assertEqual((layer["x"], layer["y"], layer["w"], layer["h"]), (40, 24, 8, 6))
        self.assertTrue(self.engine.transform_quad([(40, 24), (72, 24), (72, 48), (40, 48)]))
        self.window.refresh()
        self.assertEqual(region(), before)

        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            image = QImage(16, 12, QImage.Format.Format_RGBA8888)
            image.fill(QColor(0, 128, 255))
            source = Path(directory) / "novo.png"
            self.assertTrue(image.save(str(source)))
            self.assertTrue(self.window.smart_replace(str(source)))
            layer = active()
            self.assertEqual(layer["smart_size"], [16, 12])
            self.assertEqual((layer["x"], layer["y"], layer["w"], layer["h"]), (48, 30, 16, 12))  # mesmo centro e escala
            self.assertIn("Conteúdo substituído", self.engine.state()["status"])
            out = Path(directory) / "conteudo.png"
            self.assertTrue(self.window.smart_export(str(out)))
            exported = QImage(str(out))
            self.assertEqual((exported.width(), exported.height()), (16, 12))
            self.assertEqual(exported.pixelColor(5, 5).getRgb()[:3], (0, 128, 255))
        self.window.recorder.stop()
        steps = store.actions[index]["steps"]
        self.assertEqual([s["id"] for s in steps], ["layer.to_smart", "smart.replace"])
        self.assertTrue(steps[1]["params"]["path"].endswith("novo.png"))

        actions["layer.rasterize"].trigger()
        self.assertFalse(active()["smart"])
        self.assertTrue(actions["smart.convert"].isEnabled())
        self.window.run(CMD["UNDO"])
        self.assertTrue(active()["smart"])

    def test_color_lookup_preview_apply_and_cancel(self):
        from ui.features.color_lookup import ColorLookupDialog

        invert = "TITLE \"Inverter\"\nLUT_3D_SIZE 2\n1 1 1\n0 1 1\n1 0 1\n0 0 1\n1 1 0\n0 1 0\n1 0 0\n0 0 0\n"
        action = self.window.registry.actions["image.color_lookup"]
        self.assertTrue(action.isEnabled())
        with tempfile.TemporaryDirectory(prefix="openpixstudio-") as directory:
            path = Path(directory) / "inverter.cube"
            path.write_text(invert, encoding="utf-8")
            before = self.pixels()
            history = list(self.engine.state()["doc"]["history"])
            seen = {}

            def cancel(dialog):
                dialog.show()  # Enter aplica: o botão padrão é Aplicar, não o primeiro do rodapé
                seen["default"] = [b.text() for b in dialog.findChildren(QPushButton) if b.isDefault()]
                dialog.hide()
                dialog.slider.setValue(50)
                dialog.update_preview()
                seen["half"] = dialog.window.canvas.override.pixelColor(0, 0).red()
                dialog.preview_toggle.setChecked(False)
                dialog.update_preview()
                seen["off"] = dialog.window.canvas.override
                seen["pixels"] = self.pixels()
                return 0

            with patch.object(ColorLookupDialog, "exec", cancel):
                self.assertFalse(self.window.color_lookup(str(path)))
            self.assertLessEqual(abs(seen["half"] - 128), 1)  # metade do caminho entre branco e preto
            self.assertIsNone(seen["off"])
            self.assertEqual(seen["default"], ["Aplicar"])
            self.assertEqual(seen["pixels"], before)  # a prévia não muda o documento
            self.assertIsNone(self.window.canvas.override)
            self.assertEqual(self.engine.state()["doc"]["history"], history)

            with patch.object(ColorLookupDialog, "exec", lambda dialog: 1):
                self.assertTrue(self.window.color_lookup(str(path)))
            self.assertEqual(self.pixels()[:4], bytes((0, 0, 0, 255)))
            self.assertEqual(self.engine.state()["doc"]["history"][-1], "Consulta de cores")
            self.assertIsNone(self.engine.lut_preview(1.0))  # a tabela é solta ao fechar
            self.window.run(CMD["UNDO"])
            self.assertEqual(self.pixels(), before)

    def test_curves_dialog_presets_preview_toggle_and_auto(self):
        from ui.components.curve_editor import auto_points

        counts = [0] * 256
        for value in range(20, 201):
            counts[value] = 10
        self.assertEqual(auto_points(counts), [(20 / 255, 0.0), (200 / 255, 1.0)])
        self.assertIsNone(auto_points([0] * 255 + [5]))  # imagem chapada não tem faixa
        before = self.pixels()
        seen = {}

        def interact(dialog):
            curves = dialog.curves_panel
            curves.preset.setCurrentIndex(5)
            curves._preset_picked(5)  # Negativo
            QTest.qWait(120)
            seen["negative"] = self.pixels()
            dialog.preview_toggle.setChecked(False)
            seen["off"] = self.pixels()
            dialog.preview_toggle.setChecked(True)
            seen["on"] = self.pixels()
            curves.curve.selected = 0
            curves._sync_fields()
            curves.value_out.setValue(128)  # Entrada/Saída movem o ponto selecionado
            seen["point"] = curves.curve.points[0][0]
            seen["preset"] = curves.preset.currentText()
            seen["auto"] = curves.auto()
            dialog.reject()

        failures = self.drive_dialog(interact)
        self.window.run(self.effect_command("curves"))
        self.assertFalse(failures, failures)
        self.assertNotEqual(before, seen["negative"])
        self.assertEqual(before, seen["off"])
        self.assertEqual(seen["negative"], seen["on"])
        self.assertAlmostEqual(seen["point"][1], 128 / 255, places=3)
        self.assertEqual(seen["preset"], "Personalizada")
        self.assertFalse(seen["auto"])
        self.assertEqual(before, self.pixels())  # Cancelar não deixa rastro

    def test_preferences_apply_accent_snap_quality_and_search(self):
        from ui.dialogs.preferences import PreferencesDialog
        from ui.themes import tokens

        preferences = self.window.preferences
        self.assertEqual(preferences.values()["accent"], "violeta")
        try:
            preferences.apply("accent", "azul")
            # O design separa o destaque de estado do botão principal: no tema escuro
            # o destaque é um tom mais claro, para traços de 2 px continuarem visíveis.
            self.assertEqual(tokens(False).accent, "#5b93f0")
            self.assertEqual(tokens(False).primary, "#2f6fdb")
            self.assertEqual(tokens(True).accent, "#2f6fdb")
            self.assertEqual(tokens(True).link, "#1f57b8")
        finally:
            preferences.apply("accent", "violeta")
        self.assertEqual(tokens(False).accent, "#9b87ff")
        self.assertEqual(tokens(False).primary, "#6246ea")
        preferences.apply("snap_guides", False)
        self.assertFalse(self.window.actions["snap.snap_guides"].isChecked())
        self.assertEqual(self.engine.state()["view"]["snap_guides"], 0)
        preferences.apply("snap_guides", True)
        preferences.apply("jpeg_quality", 55)
        self.assertEqual(self.engine.state()["export"]["jpeg_quality"], 55)
        preferences.apply("theme_mode", "light")
        self.assertTrue(self.window.light)
        preferences.apply("theme_mode", "dark")
        self.assertFalse(self.window.light)
        dialog = PreferencesDialog(preferences.values(), parent=self.window)
        dialog.search.setText("destaque")
        headings = {title: heading.isVisibleTo(dialog) for title, heading, _ in dialog.sections}
        self.assertEqual(headings, {"Interface": True, "Tela": False, "Arquivos": False, "Automação": False})
        dialog.search.setText("nada disso existe")
        self.assertTrue(dialog.empty.isVisibleTo(dialog))
        received = []
        dialog.changed.connect(lambda key, value: received.append((key, value)))
        dialog.quality.setValue(80)
        self.assertEqual(received, [("jpeg_quality", 80)])


if __name__ == "__main__":
    unittest.main(verbosity=2)
