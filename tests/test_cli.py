"""Linha de comando e automação sem janela (especificacao/20).

Catálogo de comandos, subcomandos da CLI com seus códigos de saída, os servidores
`serve` (JSON por linha) e `mcp` (JSON-RPC por stdio), pastas autorizadas, o fluxo
para geração por IA (máscara da seleção → imagem externa → camada) e um processo
real para provar que a saída do MCP só tem mensagens do protocolo.
"""

import base64
import contextlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from PySide6.QtGui import QColor, QImage
from ui.automation import protocol
from ui.automation.cli import EXPORT_FORMATS, main as cli_main, parse_step, UsageError
from ui.automation.commands.common import GRADIENT_ALIASES, index_of
from ui.automation.schema import CommandError
from ui.automation.session import AutomationSession
from ui.native import GRADIENT_IDS
from ui.translations import SOURCE_LANGUAGE, set_language


def cli(*argv):
    """(código, stdout, stderr) de openpixstudio-cli no mesmo processo."""
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = cli_main([str(a) for a in argv])
    return code, out.getvalue(), err.getvalue()


def write_png(path, width, height, color):
    image = QImage(width, height, QImage.Format.Format_RGBA8888)
    image.fill(QColor(*color))
    assert image.save(str(path))


class Catalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.session = AutomationSession()

    @classmethod
    def tearDownClass(cls):
        cls.session.close()

    def test_ids_schemas_and_groups(self):
        rows = self.session.commands()
        ids = [r["id"] for r in rows]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertGreater(len(ids), 100)
        for needed in ("doc.new", "doc.open", "doc.export", "layer.place", "select.save_mask",
                       "select.load_mask", "tool.stroke", "effect.gaussian_blur", "history.undo"):
            self.assertIn(needed, ids)
        for command_id in ids:
            schema = self.session.command(command_id).input_schema()
            self.assertEqual(schema["type"], "object")
            self.assertFalse(schema["additionalProperties"])
        disabled = {r["id"]: r for r in rows if not r["enabled"]}
        self.assertIn("layer.new", disabled)  # sem documento
        self.assertEqual(disabled["layer.new"]["disabled_reason"], "nenhum documento aberto")

    def test_validation_refuses_before_the_engine(self):
        with self.assertRaisesRegex(CommandError, "desconhecido"):
            self.session.run("doc.nope")
        with self.assertRaisesRegex(CommandError, "parâmetro desconhecido"):
            self.session.run("doc.new", {"width": 10, "height": 10, "colour": "red"})
        with self.assertRaisesRegex(CommandError, "número finito|inteiro"):
            self.session.run("doc.new", {"width": float("nan"), "height": 10})
        with self.assertRaisesRegex(CommandError, "acima do máximo"):
            self.session.run("doc.new", {"width": 10 ** 6, "height": 10})
        self.assertFalse(self.session.state()["sessions"])

    def test_every_effect_runs_with_defaults(self):
        session = self.session
        session.run("doc.new", {"width": 24, "height": 16, "background": "white"})
        session.run("select.rect", {"x": 4, "y": 4, "width": 8, "height": 6})
        session.run("edit.fill", {"color": "#204080"})
        session.run("select.none")
        effects = [r["id"] for r in session.commands(group="ajuste") + session.commands(group="filtro")]
        self.assertGreater(len(effects), 30)
        for command_id in effects:
            before = len(session.state()["doc"]["history"])
            try:
                session.run(command_id)
            except CommandError as error:  # efeito recusado pelo estado: mensagem, nunca exceção crua
                self.assertTrue(str(error), command_id)
            self.assertLessEqual(len(session.state()["doc"]["history"]) - before, 1, command_id)
        session.run("doc.close", {"force": True})

    def test_paint_undo_and_pixel(self):
        session = self.session
        session.run("doc.new", {"width": 40, "height": 30, "background": "white"})
        session.run("color.set", {"foreground": "#ff0000"})
        session.run("tool.options", {"values": {"size": 6, "opacity": 1, "hardness": 1}})
        result = session.run("tool.stroke", {"tool": "brush", "points": [[5, 15], [35, 15]]})
        self.assertTrue(result["changed"])
        self.assertEqual(session.run("doc.pixel", {"x": 20, "y": 15})["hex"], "#ff0000")
        session.run("history.undo")
        self.assertEqual(session.run("doc.pixel", {"x": 20, "y": 15})["hex"], "#ffffff")
        session.run("doc.close", {"force": True})

    def test_layer_style_commands(self):
        """Ficha 23: um efeito por chamada, recusas com mensagem, limpar e rasterizar."""
        session = self.session
        session.run("doc.new", {"width": 40, "height": 30, "background": "transparent"})
        session.run("select.rect", {"x": 10, "y": 8, "width": 20, "height": 14})
        session.run("edit.fill", {"color": "#204080"})
        session.run("select.none")
        result = session.run("layer.style", {"effect": "stroke", "size": 3, "color": "#ff0000"})
        self.assertTrue(result["changed"] and result["style"])
        self.assertEqual(session.run("doc.pixel", {"x": 8, "y": 15})["hex"], "#ff0000")
        self.assertFalse(session.run("layer.style", {"effect": "stroke", "size": 3, "color": "#ff0000"})["changed"])
        session.run("layer.style", {"effect": "color_overlay", "color": "#00ff00"})
        style, _ = session.engine.layer_style(0)
        self.assertTrue(style["effects"]["stroke"]["enabled"] and style["effects"]["color_overlay"]["enabled"])
        self.assertEqual(session.run("doc.pixel", {"x": 20, "y": 15})["hex"], "#00ff00")
        with self.assertRaisesRegex(CommandError, "variant"):
            session.run("layer.style", {"effect": "satin", "variant": "pillow"})
        with self.assertRaisesRegex(CommandError, "effect"):
            session.run("layer.style", {"size": 4})
        with self.assertRaisesRegex(CommandError, "recusou"):
            session.run("layer.style", {"effect": "gradient_overlay", "size": 200})
        with self.assertRaisesRegex(CommandError, "ordem"):
            session.run("layer.style", {"blend_if_self": [50, 10, 255, 255]})
        history = session.state()["doc"]["history"]
        self.assertEqual(history[-1], "Estilo de camada")
        session.run("layer.style_bake")
        self.assertEqual(session.state()["doc"]["history"][-1], "Rasterizar estilo de camada")
        self.assertEqual(session.run("doc.pixel", {"x": 8, "y": 15})["hex"], "#ff0000")
        self.assertFalse(session.engine.layer_style(0)[1])
        session.run("history.undo")
        session.run("layer.style_clear")
        self.assertEqual(session.state()["doc"]["history"][-1], "Limpar estilo de camada")
        session.run("doc.close", {"force": True})

    def test_content_aware_commands(self):
        """Ficha 24: a mancha some com o entorno; o conteúdo muda de largura e fica centrado."""
        session = self.session
        session.run("doc.new", {"width": 48, "height": 32, "background": "white"})
        session.run("select.rect", {"x": 20, "y": 12, "width": 6, "height": 6})
        session.run("edit.fill", {"color": "#ff0000"})
        session.run("select.rect", {"x": 18, "y": 10, "width": 10, "height": 10})
        session.run("edit.content_fill")
        self.assertEqual(session.state()["doc"]["history"][-1], "Preencher sensível ao conteúdo")
        self.assertEqual(session.run("doc.pixel", {"x": 22, "y": 14})["hex"], "#ffffff")
        session.run("select.none")
        with self.assertRaisesRegex(CommandError, "content_fill"):
            session.run("edit.content_fill")  # sem seleção
        result = session.run("edit.content_scale", {"width": 40})
        self.assertEqual(result["bounds"], [4, 0, 40, 32])
        with self.assertRaisesRegex(CommandError, "content_scale"):
            session.run("edit.content_scale", {"width": 200})
        session.run("doc.close", {"force": True})

    def test_liquify_command(self):
        """Ficha 25: inflar no lugar aumenta o quadrado; traço que não muda nada e camada bloqueada recusam."""
        session = self.session
        session.run("doc.new", {"width": 48, "height": 32, "background": "white"})
        session.run("select.rect", {"x": 20, "y": 12, "width": 8, "height": 8})
        session.run("edit.fill", {"color": "#000000"})
        session.run("select.none")
        history = len(session.state()["doc"]["history"])
        self.assertEqual(session.run("doc.pixel", {"x": 18, "y": 16})["hex"], "#ffffff")
        session.run("layer.liquify", {"tool": "bloat", "points": [[24, 16]], "size": 20, "pressure": 100,
                                      "repeat": 5})
        doc = session.state()["doc"]
        self.assertEqual(doc["history"][-1], "Liquefazer")
        self.assertEqual(len(doc["history"]), history + 1)
        self.assertEqual(session.run("doc.pixel", {"x": 18, "y": 16})["hex"], "#000000")
        self.assertEqual(session.run("doc.pixel", {"x": 2, "y": 2})["hex"], "#ffffff")  # fora do pincel
        with self.assertRaisesRegex(CommandError, "layer.liquify"):
            session.run("layer.liquify", {"tool": "push", "points": [[24, 16]]})  # empurrar sem movimento
        session.run("layer.set", {"locked": True})
        history = len(session.state()["doc"]["history"])
        with self.assertRaisesRegex(CommandError, "layer.liquify"):
            session.run("layer.liquify", {"tool": "bloat", "points": [[24, 16]]})
        self.assertEqual(len(session.state()["doc"]["history"]), history)
        session.run("doc.close", {"force": True})

    def test_color_lookup_command(self):
        """Ficha 29: uma LUT .cube inverte a camada; intensidade, seleção e erros com linha."""
        session = self.session
        with tempfile.TemporaryDirectory() as folder:
            invert = Path(folder) / "inverter.cube"
            rows = [f"{1 - r} {1 - g} {1 - b}" for b in (0, 1) for g in (0, 1) for r in (0, 1)]
            invert.write_text("TITLE \"Inverter\"\nLUT_3D_SIZE 2\n" + "\n".join(rows) + "\n", encoding="utf-8")
            broken = Path(folder) / "quebrada.cube"
            broken.write_text("LUT_3D_SIZE 2\n0 0 0\n1 x 1\n", encoding="utf-8")
            session.run("doc.new", {"width": 24, "height": 16, "background": "white"})
            history = len(session.state()["doc"]["history"])
            session.run("select.rect", {"x": 0, "y": 0, "width": 12, "height": 16})
            result = session.run("effect.color_lookup", {"path": str(invert)})
            self.assertEqual(result["amount"], 100)
            doc = session.state()["doc"]
            self.assertEqual(doc["history"][-1], "Consulta de cores")
            self.assertEqual(session.run("doc.pixel", {"x": 4, "y": 8})["hex"], "#000000")
            self.assertEqual(session.run("doc.pixel", {"x": 20, "y": 8})["hex"], "#ffffff")  # fora da seleção
            session.run("history.undo")
            self.assertEqual(session.run("doc.pixel", {"x": 4, "y": 8})["hex"], "#ffffff")
            session.run("select.none")
            session.run("effect.color_lookup", {"path": str(invert), "amount": 50})
            self.assertIn(session.run("doc.pixel", {"x": 20, "y": 8})["hex"], ("#7f7f7f", "#808080"))
            history = len(session.state()["doc"]["history"])
            with self.assertRaisesRegex(CommandError, "Linha 3"):
                session.run("effect.color_lookup", {"path": str(broken)})
            with self.assertRaisesRegex(CommandError, "extensão"):
                session.run("effect.color_lookup", {"path": str(Path(folder) / "x.png")})
            self.assertEqual(len(session.state()["doc"]["history"]), history)
            session.run("doc.close", {"force": True})

    def test_smart_object_commands(self):
        """Ficha 32: converter, reduzir e voltar sem perda, substituir e exportar o conteúdo."""
        session = self.session
        with tempfile.TemporaryDirectory() as folder:
            blue = Path(folder) / "azul.png"
            session.run("doc.new", {"width": 8, "height": 6, "background": "white"})
            session.run("edit.fill", {"color": "#0080ff"})
            session.run("doc.export", {"path": str(blue)})
            session.run("doc.close", {"force": True})
            session.run("doc.new", {"width": 32, "height": 24, "background": "white"})
            session.run("select.rect", {"x": 0, "y": 0, "width": 16, "height": 24})
            session.run("edit.fill", {"color": "#ff0000"})
            session.run("select.none")
            before = session.run("doc.pixel", {"x": 15, "y": 3})["hex"], session.run("doc.pixel", {"x": 16, "y": 3})["hex"]
            session.run("layer.to_smart")
            row = session.inspect()["document"]["layers"][0]
            self.assertTrue(row["smart"])
            self.assertEqual(session.state()["doc"]["history"][-1], "Converter em objeto inteligente")
            with self.assertRaises(CommandError):  # pixels protegidos até rasterizar
                session.run("edit.fill", {"color": "#00ff00"})
            session.run("layer.transform", {"scale_x": 0.25, "scale_y": 0.25})
            session.run("layer.transform", {"scale_x": 4, "scale_y": 4})
            after = session.run("doc.pixel", {"x": 15, "y": 3})["hex"], session.run("doc.pixel", {"x": 16, "y": 3})["hex"]
            self.assertEqual(after, before)  # a borda nítida volta: gerado do original
            result = session.run("smart.replace", {"path": str(blue)})
            self.assertEqual(result["size"], [8, 6])
            self.assertEqual(result["bounds"], [12, 9, 8, 6])
            self.assertEqual(session.run("doc.pixel", {"x": 15, "y": 11})["hex"], "#0080ff")
            out = Path(folder) / "conteudo.png"
            session.run("smart.export", {"path": str(out)})
            self.assertTrue(out.exists())
            with self.assertRaisesRegex(CommandError, "extensão"):
                session.run("smart.export", {"path": str(Path(folder) / "x.cube")})
            session.run("layer.rasterize")
            self.assertFalse(session.inspect()["document"]["layers"][0]["smart"])
            with self.assertRaises(CommandError):
                session.run("smart.replace", {"path": str(blue)})
            session.run("doc.close", {"force": True})

    def test_shape_layer_command(self):
        """Ficha 26: retângulo, polígono e linha como camadas de forma; medidas ruins recusam."""
        session = self.session
        session.run("doc.new", {"width": 64, "height": 48, "background": "white"})
        result = session.run("layer.shape", {"kind": "rect", "x": 10, "y": 10, "width": 20, "height": 10,
                                             "radius": 5, "color": "#ff0000"})
        self.assertEqual(result["index"], 1)
        doc = session.state()["doc"]
        self.assertEqual((doc["layers"][1]["kind"], doc["layers"][1]["shape"]), (3, 1))
        self.assertEqual(doc["history"][-1], "Nova forma")
        self.assertEqual(session.run("doc.pixel", {"x": 15, "y": 15})["hex"], "#ff0000")
        self.assertEqual(session.run("doc.pixel", {"x": 10, "y": 10})["hex"], "#ffffff")  # canto arredondado
        self.assertEqual(session.run("doc.pixel", {"x": 9, "y": 15})["hex"], "#ffffff")
        session.run("layer.shape", {"kind": "polygon", "x": 48, "y": 24, "radius": 10, "sides": 6,
                                    "color": "#0000ff"})
        self.assertEqual(session.run("doc.pixel", {"x": 48, "y": 24})["hex"], "#0000ff")
        session.run("layer.shape", {"kind": "line", "points": [[0, 40], [63, 40]], "line_width": 4,
                                    "color": "#00ff00"})
        self.assertEqual(session.run("doc.pixel", {"x": 30, "y": 40})["hex"], "#00ff00")
        self.assertEqual(session.engine.layer_path(1)[:2], [0.0, 1.0])  # não-zero, um subcaminho
        self.assertIsNone(session.engine.layer_path(0))
        history = len(session.state()["doc"]["history"])
        with self.assertRaisesRegex(CommandError, "layer.shape"):
            session.run("layer.shape", {"kind": "rect", "x": 0, "y": 0, "width": 0, "height": 5})
        with self.assertRaisesRegex(CommandError, "layer.shape"):
            session.run("layer.shape", {"kind": "polygon", "x": 5, "y": 5})
        self.assertEqual(len(session.state()["doc"]["history"]), history)
        session.run("doc.close", {"force": True})

    def test_shape_path_commands(self):
        """Ficha 26: caminho em JSON — criar com kind=path, ler com layer.path, trocar com layer.set_path."""
        session = self.session
        session.run("doc.new", {"width": 64, "height": 48, "background": "white"})
        square = {"rule": "nonzero", "subpaths": [
            {"closed": True, "points": [[10, 10], [40, 10], [40, 40], [10, 40]]},
            {"closed": True, "points": [[20, 20], [20, 30], [30, 30], [30, 20]]}]}  # sentido contrário: furo
        index = session.run("layer.shape", {"kind": "path", "path": square, "color": "#ff0000"})["index"]
        self.assertEqual(session.run("doc.pixel", {"x": 15, "y": 15})["hex"], "#ff0000")
        self.assertEqual(session.run("doc.pixel", {"x": 25, "y": 25})["hex"], "#ffffff")
        read = session.run("layer.path", {"index": index})
        self.assertEqual(read["path"], square)
        curve = {"rule": "evenodd", "subpaths": [{"closed": True, "points": [
            [10, 10, 10, 10, 30, 0], [40, 40], [10, 40]]}]}
        session.run("layer.set_path", {"path": curve})
        self.assertEqual(session.state()["doc"]["history"][-1], "Editar forma")
        self.assertEqual(session.run("layer.path", {})["path"], curve)
        self.assertEqual(session.run("doc.pixel", {"x": 25, "y": 25})["hex"], "#ff0000")
        session.run("history.undo", {})
        self.assertEqual(session.run("layer.path", {})["path"], square)
        history = session.state()["doc"]["history"]  # o estado desfeito continua para refazer
        with self.assertRaisesRegex(CommandError, "layer.path"):
            session.run("layer.path", {"index": 0})
        with self.assertRaisesRegex(CommandError, "caminho"):
            session.run("layer.set_path", {"path": {"subpaths": [{"points": [[1, 2, 3]]}]}})
        with self.assertRaisesRegex(CommandError, "layer.shape"):
            session.run("layer.shape", {"kind": "path"})
        self.assertEqual(session.state()["doc"]["history"], history)
        session.run("doc.close", {"force": True})

    def test_refine_selection_command(self):
        """Ficha 24: refinar com difusão vira seleção macia; saída como nova camada com máscara."""
        session = self.session
        session.run("doc.new", {"width": 40, "height": 30, "background": "white"})
        with self.assertRaisesRegex(CommandError, "seleção"):
            session.run("select.refine", {"feather": 4})
        session.run("select.rect", {"x": 10, "y": 8, "width": 20, "height": 14})
        session.run("select.refine", {"feather": 4, "radius": 3})
        self.assertEqual(session.state()["doc"]["history"][-1], "Refinar seleção")
        session.run("select.refine", {"shift": 2, "output": "new_layer"})
        doc = session.state()["doc"]
        self.assertEqual(len(doc["layers"]), 2)
        self.assertTrue(doc["layers"][1]["mask"] and not doc["layers"][0]["visible"] and not doc["selection"])
        session.run("doc.close", {"force": True})


class GenerationWorkflow(unittest.TestCase):
    """O que um gerador de imagens por IA precisa: máscara da área, imagem de volta numa camada."""

    def test_mask_out_image_back_in(self):
        with tempfile.TemporaryDirectory() as folder, AutomationSession() as session:
            folder = Path(folder)
            session.run("doc.new", {"width": 32, "height": 20, "background": "white"})
            session.run("select.rect", {"x": 4, "y": 6, "width": 10, "height": 5})
            saved = session.run("select.save_mask", {"path": str(folder / "mask.png")})
            self.assertTrue(saved["selection"])
            mask = QImage(str(folder / "mask.png"))
            self.assertEqual((mask.width(), mask.height()), (32, 20))
            self.assertEqual(QColor(mask.pixel(5, 7)).red(), 255)
            self.assertEqual(QColor(mask.pixel(20, 2)).red(), 0)

            session.run("select.none")
            loaded = session.run("select.load_mask", {"path": str(folder / "mask.png")})
            self.assertTrue(loaded["selection"])
            self.assertEqual(session.state()["doc"]["selection_bounds"], [4, 6, 10, 5])
            with self.assertRaisesRegex(CommandError, "tamanho do documento|documento tem"):
                write_png(folder / "small.png", 8, 8, (255, 255, 255, 255))
                session.run("select.load_mask", {"path": str(folder / "small.png")})

            write_png(folder / "generated.png", 10, 5, (0, 200, 0, 255))
            layers = len(session.state()["doc"]["layers"])
            placed = session.run("layer.place", {"path": str(folder / "generated.png"), "x": 4, "y": 6})
            self.assertEqual(placed["bounds"], [4, 6, 10, 5])
            self.assertEqual(len(session.state()["doc"]["layers"]), layers + 1)
            self.assertEqual(session.state()["doc"]["layers"][-1]["name"], "generated")
            session.run("layer.mask", {"operation": "add", "mode": "from_selection"})
            self.assertEqual(session.run("doc.pixel", {"x": 8, "y": 8})["hex"], "#00c800")
            self.assertEqual(session.run("doc.pixel", {"x": 20, "y": 2})["hex"], "#ffffff")
            centered = session.run("layer.place", {"path": str(folder / "generated.png")})
            self.assertEqual(centered["bounds"], [11, 7, 10, 5])
            session.run("history.undo")
            self.assertEqual(len(session.state()["doc"]["layers"]), layers + 1)


class CommandLine(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())

    def test_step_parsing(self):
        self.assertEqual(parse_step(["effect.x", "radius=4", "name=Olá", "on=true", "p=[1,2]"]),
                         {"id": "effect.x", "params": {"radius": 4, "name": "Olá", "on": True, "p": [1, 2]}})
        self.assertEqual(parse_step(["a.b", '{"k": 1}']), {"id": "a.b", "params": {"k": 1}})
        for bad in (["a.b", "semigual"], ["a.b", "k=1", "k=2"], ["a.b", "{nope"], ["a.b", "{}", "k=1"]):
            with self.assertRaises(UsageError):
                parse_step(bad)

    def test_output_formats_agree_with_the_dialog_and_the_writer(self):
        """As três tabelas de formato de saída dizem a mesma coisa.

        A CLI oferece os formatos, o diálogo de lote procura o rótulo de cada um e o
        gravador diz em que extensão cada um sai. Trocar a extensão numa tabela e
        esquecer a outra já deixou o diálogo estourar em todo formato: a chave do nome
        anterior do programa ficou órfã quando a CLI passou a dizer `opx`.
        """
        from ui.automation.batch import OUTPUT_FORMATS, WRITABLE
        from ui.features.actions import FORMAT_LABELS

        self.assertEqual(OUTPUT_FORMATS, EXPORT_FORMATS)
        self.assertEqual(sorted(OUTPUT_FORMATS), sorted(FORMAT_LABELS),
                         "formato oferecido sem rótulo no diálogo, ou rótulo sem formato")
        self.assertEqual(sorted(OUTPUT_FORMATS), sorted({v.lstrip(".") for v in WRITABLE.values()}),
                         "formato oferecido que o gravador não escreve, ou o contrário")

    def test_run_convert_info_and_exit_codes(self):
        out_png, project = self.folder / "out.png", self.folder / "out.opx"
        code, stdout, _ = cli("run", "--new", "30x20:transparent", "--cmd", "color.set", "foreground=#3366cc",
                              "--cmd", "select.rect", "x=2", "y=2", "width=10", "height=8", "--cmd", "edit.fill",
                              "--out", out_png, "--save", project)
        self.assertEqual(code, 0, stdout)
        report = json.loads(stdout)
        self.assertTrue(report["ok"])
        self.assertEqual(report["completed"], 6)
        image = QImage(str(out_png))
        self.assertEqual(image.pixelColor(5, 5).name(), "#3366cc")
        self.assertEqual(image.pixelColor(25, 15).alpha(), 0)

        code, stdout, _ = cli("info", project)
        self.assertEqual(code, 0)
        info = json.loads(stdout)
        self.assertEqual((info["width"], info["height"], len(info["layers"])), (30, 20, 1))

        code, stdout, _ = cli("convert", out_png, self.folder / "small.jpg", "--width", "15", "--quality", "80")
        self.assertEqual(code, 0)
        self.assertEqual(QImage(str(self.folder / "small.jpg")).size().toTuple(), (15, 10))

        code, _, stderr = cli("run", "--new", "10x10", "--cmd", "select.rect", "x=1")
        self.assertEqual(code, 1)
        self.assertIn("precisa do parâmetro `y`", stderr)
        code, _, stderr = cli("run", "--new", "10x10", "--cmd", "select.rect", "semigual")
        self.assertEqual(code, 2)
        code, _, _ = cli("convert", out_png, self.folder / "x.webp")
        self.assertEqual(code, 2)
        code, _, _ = cli("run", "--fromat", "png")
        self.assertEqual(code, 2)
        code, _, stderr = cli("info", self.folder / "missing.png")
        self.assertEqual(code, 1)
        self.assertIn("missing.png", stderr)

    def test_export_sixteen_bits(self):
        """`--depth 16` grava PNG/TIFF/PSD de 16 bits por canal; outros formatos e valores são recusados."""
        source = self.folder / "cor.png"
        write_png(source, 6, 4, (51, 102, 204, 255))
        for name in ("p16.png", "p16.tif"):
            code, stdout, stderr = cli("convert", source, self.folder / name, "--depth", "16")
            self.assertEqual(code, 0, stderr)
            image = QImage(str(self.folder / name))
            self.assertEqual(image.depth(), 64, name)  # 16 bits × 4 canais
            self.assertEqual(image.pixelColor(2, 2).name(), "#3366cc")
            self.assertEqual(image.pixelColor(2, 2).rgba64().red(), 51 * 257)
        code, stdout, stderr = cli("convert", source, self.folder / "p16.psd", "--depth", "16")
        self.assertEqual(code, 0, stderr)
        self.assertEqual((self.folder / "p16.psd").read_bytes()[22:24], b"\x00\x10")
        code, stdout, _ = cli("info", self.folder / "p16.png")
        self.assertEqual(code, 0)
        self.assertEqual((json.loads(stdout)["width"], json.loads(stdout)["height"]), (6, 4))
        code, _, stderr = cli("convert", source, self.folder / "p16.jpg", "--depth", "16")
        self.assertEqual(code, 1)
        self.assertIn("16 bits por canal só em", stderr)
        code, _, _ = cli("convert", source, self.folder / "p12.png", "--depth", "12")
        self.assertEqual(code, 2)
        code, _, stderr = cli("run", "--new", "4x4", "--cmd", "doc.export", f"path={self.folder / 'x.png'}", "depth=12")
        self.assertEqual(code, 1)
        self.assertIn("8 ou 16", stderr)

    def test_script_and_batch(self):
        source, target = self.folder / "in", self.folder / "out"
        source.mkdir()
        for name, color in (("a.png", (255, 0, 0, 255)), ("b.png", (0, 0, 255, 255))):
            write_png(source / name, 12, 8, color)
        (source / "notes.txt").write_text("ignorado", encoding="utf-8")
        script = self.folder / "steps.json"
        script.write_text(json.dumps({"steps": [{"id": "effect.invert"}, {"id": "image.resize",
                                                                          "params": {"width": 6, "height": 4}}]}),
                          encoding="utf-8")
        code, stdout, _ = cli("batch", "--script", script, "--in", source, "--out", target, "--format", "jpg",
                              "--suffix=-inv")  # valor que começa com "-" vai com "="
        self.assertEqual(code, 0, stdout)
        report = json.loads(stdout)
        self.assertEqual((report["files"], report["failed"]), (2, 0))
        inverted = QImage(str(target / "a-inv.jpg"))
        self.assertEqual(inverted.size().toTuple(), (6, 4))
        self.assertLess(inverted.pixelColor(2, 2).red(), 20)
        self.assertGreater(inverted.pixelColor(2, 2).green(), 230)
        code, _, stderr = cli("batch", "--script", script, "--in", source, "--out", source)
        self.assertEqual(code, 2)
        self.assertIn("--in-place", stderr)

        code, stdout, _ = cli("run", source / "b.png", "--script", script, "--out", self.folder / "b.png")
        self.assertEqual(code, 0)
        self.assertEqual(QImage(str(self.folder / "b.png")).size().toTuple(), (6, 4))

    def test_commands_and_describe(self):
        code, stdout, _ = cli("commands", "--group", "camada", "--json")
        self.assertEqual(code, 0)
        rows = json.loads(stdout)
        self.assertTrue(rows and all(r["group"] == "camada" for r in rows))
        code, stdout, _ = cli("describe", "layer.place", "--json")
        described = json.loads(stdout)
        self.assertEqual(described["input_schema"]["required"], ["path"])
        code, _, stderr = cli("describe", "layer.plac")
        self.assertEqual(code, 2)
        self.assertIn("layer.place", stderr)


def converse(server, session, messages):
    source = io.BytesIO(b"".join((m if isinstance(m, bytes) else json.dumps(m).encode()) + b"\n" for m in messages))
    sink = io.BytesIO()
    server(session, source, sink)
    return [json.loads(line) for line in sink.getvalue().splitlines()]


class Servers(unittest.TestCase):
    def test_serve_json_lines(self):
        with AutomationSession(read_roots=[]) as session:
            replies = converse(protocol.serve, session, [
                {"id": 1, "method": "info"},
                {"id": 2, "method": "run", "params": {"id": "doc.new", "params": {"width": 20, "height": 10}}},
                {"id": 3, "method": "batch", "params": {"steps": [{"id": "select.all"}, {"id": "edit.fill",
                                                                                         "params": {"color": "#ff8800"}}]}},
                {"id": 4, "method": "preview", "params": {"max_side": 16}},
                b"{not json",
                {"id": 5, "method": "nope"},
                {"id": 6, "method": "run", "params": {"id": "doc.export", "params": {"path": "x.png"}}},
                {"id": 7, "method": "quit"},
                {"id": 8, "method": "info"},
            ])
        self.assertEqual([r["id"] for r in replies], [1, 2, 3, 4, None, 5, 6, 7])
        self.assertTrue(replies[0]["result"]["restricted"])
        self.assertTrue(replies[2]["result"]["ok"])
        png = QImage.fromData(base64.b64decode(replies[3]["result"]["png_base64"]))
        self.assertEqual(png.pixelColor(5, 3).name(), "#ff8800")
        self.assertFalse(replies[4]["ok"])
        self.assertIn("método desconhecido", replies[5]["error"])
        self.assertIn("pasta de gravação", replies[6]["error"])

    def test_mcp_handshake_tools_and_roots(self):
        with tempfile.TemporaryDirectory() as allowed, tempfile.TemporaryDirectory() as other:
            with AutomationSession(read_roots=[allowed], write_root=allowed) as session:
                replies = converse(protocol.mcp, session, [
                    {"jsonrpc": "2.0", "id": 1, "method": "initialize",
                     "params": {"protocolVersion": "2025-06-18", "capabilities": {},
                                "clientInfo": {"name": "teste", "version": "1"}}},
                    {"jsonrpc": "2.0", "method": "notifications/initialized"},
                    {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
                    {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {
                        "name": "run_command", "arguments": {"id": "doc.new", "params": {"width": 16, "height": 16}}}},
                    {"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {
                        "name": "run_command", "arguments": {"id": "doc.export", "params": {"path": "ok.png"}}}},
                    {"jsonrpc": "2.0", "id": 5, "method": "tools/call", "params": {
                        "name": "run_command",
                        "arguments": {"id": "doc.export", "params": {"path": str(Path(other) / "fora.png")}}}},
                    {"jsonrpc": "2.0", "id": 6, "method": "tools/call", "params": {
                        "name": "preview_document", "arguments": {"max_side": 32}}},
                    {"jsonrpc": "2.0", "id": 7, "method": "tools/call", "params": {
                        "name": "run_batch", "arguments": {"steps": [{"id": "select.all"}, {"id": "nope.x"}]}}},
                    {"jsonrpc": "2.0", "id": 8, "method": "resources/list"},
                    {"jsonrpc": "2.0", "id": 9, "method": "tools/call", "params": {"name": "apagar_tudo"}},
                    {"jsonrpc": "2.0", "id": 10, "method": "ping"},
                ])
            self.assertTrue((Path(allowed) / "ok.png").exists())
            self.assertFalse((Path(other) / "fora.png").exists())
        by_id = {r["id"]: r for r in replies}
        self.assertNotIn(None, by_id)  # a notificação não teve resposta
        self.assertEqual(by_id[1]["result"]["protocolVersion"], "2025-06-18")
        self.assertIn("tools", by_id[1]["result"]["capabilities"])
        names = {t["name"] for t in by_id[2]["result"]["tools"]}
        self.assertEqual(names, {"list_commands", "describe_command", "run_command", "run_batch",
                                 "inspect_document", "preview_document"})
        self.assertFalse(by_id[3]["result"]["isError"])
        self.assertFalse(by_id[4]["result"]["isError"])
        self.assertTrue(by_id[5]["result"]["isError"])
        self.assertIn("fora das pastas autorizadas", by_id[5]["result"]["content"][0]["text"])
        image = by_id[6]["result"]["content"][0]
        self.assertEqual((image["type"], image["mimeType"]), ("image", "image/png"))
        self.assertTrue(by_id[7]["result"]["isError"])
        self.assertEqual(by_id[8]["error"]["code"], protocol.METHOD_NOT_FOUND)
        self.assertEqual(by_id[9]["error"]["code"], protocol.INVALID_PARAMS)
        self.assertEqual(by_id[10]["result"], {})

    def test_long_line_is_refused_without_stopping(self):
        with AutomationSession(read_roots=[]) as session:
            huge = b'{"id": 1, "method": "info", "pad": "' + b"x" * (protocol.MAX_LINE + 10) + b'"}'
            replies = converse(protocol.serve, session, [huge, {"id": 2, "method": "info"}])
        self.assertFalse(replies[0]["ok"])
        self.assertTrue(replies[1]["ok"])


class RealProcess(unittest.TestCase):
    def test_mcp_stdout_has_only_protocol_messages(self):
        messages = [
            {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2024-11-05"}},
            {"jsonrpc": "2.0", "method": "notifications/initialized"},
            {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {
                "name": "run_command", "arguments": {"id": "layer.text", "params": {"text": "Olá"}}}},
            {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {
                "name": "run_command", "arguments": {"id": "doc.new", "params": {"width": 64, "height": 32}}}},
            {"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {
                "name": "run_command", "arguments": {"id": "layer.text", "params": {"text": "Olá", "size": 12}}}},
        ]
        payload = "".join(json.dumps(m, ensure_ascii=False) + "\n" for m in messages).encode("utf-8")
        environment = {**os.environ, "PYTHONPATH": str(ROOT), "QT_QPA_PLATFORM": "offscreen"}
        done = subprocess.run([sys.executable, "-B", "-m", "ui.cli", "mcp"], input=payload, capture_output=True,
                              timeout=120, env=environment, cwd=tempfile.gettempdir())
        self.assertEqual(done.returncode, 0, done.stderr.decode("utf-8", "replace"))
        replies = [json.loads(line) for line in done.stdout.decode("utf-8").splitlines()]
        self.assertEqual([r["id"] for r in replies], [1, 2, 3, 4])
        self.assertEqual(replies[0]["result"]["protocolVersion"], "2024-11-05")
        self.assertTrue(replies[1]["result"]["isError"])  # sem documento
        self.assertFalse(replies[3]["result"]["isError"], replies[3])

        version = subprocess.run([sys.executable, "-B", "-m", "ui.cli", "--version"], capture_output=True,
                                 timeout=60, env=environment)
        self.assertEqual(version.returncode, 0)
        self.assertIn(b"OpenPix Studio", version.stdout)


class StableIds(unittest.TestCase):
    """Os valores que os comandos aceitam não mudam com o idioma da interface.

    Antes, `blend` e `gradient` casavam pelo rótulo que o painel mostra, que era
    português. Traduzir a interface teria mudado a API: o mesmo script pararia de
    funcionar numa máquina em inglês. Agora o contrato é o id — o mesmo que o
    .opx grava — e o rótulo antigo vale como apelido, para não quebrar quem já
    escreveu script.
    """

    @classmethod
    def setUpClass(cls):
        cls.session = AutomationSession()
        cls.session.run("doc.new", {"width": 8, "height": 6})

    @classmethod
    def tearDownClass(cls):
        cls.session.close()

    def blend(self):
        return self.session.inspect()["document"]["layers"][0]["blend"]

    def test_blend_takes_the_stable_id(self):
        self.session.run("layer.set", {"index": 0, "blend": "multiply"})
        self.assertEqual(self.blend(), "multiply")

    def test_blend_still_takes_the_old_label(self):
        self.session.run("layer.set", {"index": 0, "blend": "Dissolver"})
        self.assertEqual(self.blend(), "dissolve")

    def test_blend_refuses_the_screen_label(self):
        """"Multiply" é o que a interface em inglês mostra, não um valor do contrato."""
        with self.assertRaises(CommandError) as caso:
            self.session.run("layer.set", {"index": 0, "blend": "Multiply"})
        self.assertIn("multiply", str(caso.exception))  # o erro ensina o id

    def test_inspect_reports_what_it_accepts(self):
        inspecao = self.session.inspect()
        self.assertIn("multiply", inspecao["blend_modes"])
        self.assertNotIn("Multiplicar", inspecao["blend_modes"])
        self.session.run("layer.set", {"index": 0, "blend": inspecao["blend_modes"][3]})

    def test_gradient_takes_the_id_and_the_old_label(self):
        """O id e o rótulo antigo caem no mesmo degradê; o rótulo da tela, não."""
        for id_estavel, apelido in (("reflected", "refletido"), ("diamond", "losango")):
            with self.subTest(gradiente=id_estavel):
                self.assertEqual(index_of(id_estavel, GRADIENT_IDS, GRADIENT_ALIASES, "gradient"),
                                 index_of(apelido, GRADIENT_IDS, GRADIENT_ALIASES, "gradient"))
                for valor in (id_estavel, apelido):
                    self.session.run("layer.new_fill", {"kind": "gradient", "gradient": valor})
                    self.session.run("layer.delete", {})
        with self.assertRaises(CommandError):
            self.session.run("layer.new_fill", {"kind": "gradient", "gradient": "Losango"})

    def test_the_catalogue_advertises_only_the_ids(self):
        linha = next(r for r in self.session.commands() if r["id"] == "layer.new_fill")
        escolhas = next(p["choices"] for p in linha["params"] if p["name"] == "gradient")
        self.assertEqual(escolhas, ["linear", "radial", "angular", "reflected", "diamond"])

    def test_describe_lists_the_blending_modes(self):
        """Quem lê o catálogo aprende os valores sem precisar de uma segunda chamada."""
        linha = next(r for r in self.session.commands() if r["id"] == "layer.set")
        escolhas = next(p["choices"] for p in linha["params"] if p["name"] == "blend")
        self.assertEqual(escolhas, self.session.inspect()["blend_modes"])
        self.assertNotIn("Multiplicar", escolhas)  # o apelido fica fora do catálogo

    def test_the_ids_do_not_follow_the_interface_language(self):
        antes = self.session.inspect()["blend_modes"]
        set_language("en")
        self.addCleanup(set_language, SOURCE_LANGUAGE)
        self.assertEqual(AutomationSession().inspect()["blend_modes"], antes)


if __name__ == "__main__":
    unittest.main()
