"""Forma do JSON de estado (`qx_state`) e do catálogo (`qx_catalog`): teste dourado.

A interface, a automação e a ponte leem esses dois JSON por nome de campo. Um campo
renomeado, removido ou com o tipo trocado quebraria a leitura em silêncio (um `.get`
devolve None). Este teste monta um documento com todos os tipos de camada e de dado
(pixels, grupo, ajuste, preenchimento, texto, objeto inteligente, máscara, recorte, vínculo, seleção, guias,
canais, prévia de efeito, área de transferência, duas sessões) e compara a forma — o
caminho de cada campo e o tipo dele — com `tests/golden/state-shape.txt`.

Mudança intencional na forma: regere o arquivo com OPENPIXSTUDIO_UPDATE_GOLDEN=1, confira o
diff e atualize quem lê o campo (ui/, ui/automation, especificacao/20).
"""

import json
import os
from pathlib import Path
import sys
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from PySide6.QtWidgets import QApplication  # noqa: E402
from ui.automation.session import AutomationSession  # noqa: E402

GOLDEN = ROOT / "tests" / "golden" / "state-shape.txt"
APP = QApplication.instance() or QApplication([])  # o texto é desenhado pelo Qt

# Objetos cujas chaves são dados (ids de parâmetro do efeito em prévia), não campos.
MAPS = {"state.effect.values"}


def kind(value):
    if isinstance(value, bool):
        return "bool"
    if isinstance(value, (int, float)):
        return "number"  # o motor grava 1 e 1.5 pelo mesmo caminho: inteiro e real não se distinguem
    if isinstance(value, str):
        return "string"
    if value is None:
        return "null"
    return "list" if isinstance(value, list) else "object"


def shape(value, path, out):
    """Acrescenta em `out` {caminho: {tipos}}; listas juntam os elementos e marcam com `?`
    o campo que falta em algum deles."""
    out.setdefault(path, set()).add(kind(value))
    if isinstance(value, dict):
        if path in MAPS:
            for item in value.values():
                shape(item, path + ".*", out)
            return
        for key, item in value.items():
            shape(item, f"{path}.{key}", out)
    elif isinstance(value, list) and value:
        parts = []
        for item in value:
            part = {}
            shape(item, path + "[]", part)
            # chave sem o `?` de uma lista interna, mais se ela já era opcional lá dentro
            parts.append({key.rstrip("?"): (types, key.endswith("?")) for key, types in part.items()})
        for key in set().union(*parts):
            types = set().union(*(p[key][0] for p in parts if key in p))
            # opcional: algum elemento tem o objeto-pai e não tem o campo (lista vazia não conta)
            above = parent(key)
            optional = any(p[key][1] for p in parts if key in p) or any(
                key not in p and above in p and "object" in p[above][0] for p in parts)
            out.setdefault(key + ("?" if optional else ""), set()).update(types)


def parent(path):
    if path.endswith("[]"):
        return path[:-2]
    return path[:path.rfind(".")] if "." in path else None


def render(value, root):
    out = {}
    shape(value, root, out)
    return [f"{path}: {'|'.join(sorted(types))}" for path, types in sorted(out.items())]


def scenario():
    """Sessão de automação com o documento que exercita todos os campos."""
    s = AutomationSession()
    s.run("doc.new", {"width": 64, "height": 48, "background": "white"})
    s.run("layer.new", {"name": "Pixels"})
    s.run("select.rect", {"x": 8, "y": 8, "width": 20, "height": 16})
    s.run("edit.fill", {"color": "#cc0000"})
    s.engine.call("define_pattern", "Padrão")
    s.run("edit.copy_merged")
    s.run("layer.mask", {"operation": "add", "mode": "from_selection"})
    s.run("layer.to_smart")  # objeto inteligente: smart, smart_size e smart_quad
    s.run("channel.save", {"name": "Alfa"})
    s.run("guide.add", {"orientation": "vertical", "position": 12.5})
    s.run("guide.add", {"orientation": "horizontal", "position": 20})
    s.run("layer.new_fill", {"kind": "gradient", "color": "#ff0000", "color2": "#0000ff"})
    s.run("layer.clip", {})  # base: a camada Pixels logo abaixo
    s.run("layer.new_adjustment", {"effect": "levels"})
    s.run("layer.new_fill", {"kind": "pattern", "pattern": 0})
    s.run("layer.group")
    s.run("layer.text", {"text": "Oi", "size": 12, "x": 2, "y": 2})
    s.run("layer.pick", {"indices": [1, 2]})
    s.run("layer.link")
    s.run("doc.new", {"width": 16, "height": 16, "background": "transparent"})
    s.run("doc.activate", {"index": 0})
    return s


class StateShape(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.session = scenario()
        engine = cls.session.engine
        engine.call("viewport", 640.0, 480.0)
        engine.call("tool", 7)  # traço do pincel: o cursor do pincel fica como overlay
        engine.call("pointer", 0, 300.0, 220.0, 1, 0)
        engine.call("pointer", 1, 340.0, 260.0, 1, 0)
        engine.call("pointer", 2, 340.0, 260.0, 1, 0)
        first = next(e for e in engine.catalog() if e["params"])
        effect_first = engine.state()["effect_first"]
        engine.call("command", effect_first + engine.catalog().index(first))  # prévia aberta
        cls.state = engine.state()
        engine.call("effect_end", 0)
        cls.catalog = json.loads(engine.call("catalog"))

    @classmethod
    def tearDownClass(cls):
        cls.session.close()

    def test_scenario_covers_every_kind(self):
        doc = self.state["doc"]
        kinds = {layer["kind"] for layer in doc["layers"]}
        self.assertEqual(kinds, {0, 1, 2, 3})  # pixels, grupo, ajuste, preenchimento
        layers = doc["layers"]
        self.assertTrue(any(layer["generated"] for layer in layers))
        self.assertTrue(any(layer["mask"] for layer in layers))
        self.assertTrue(any(layer["smart"] for layer in layers))
        self.assertTrue(any(layer["clipped"] for layer in layers))
        self.assertTrue(any(layer["link"] for layer in layers))
        self.assertTrue(any("pattern" in layer.get("fill", {}) for layer in layers))
        self.assertTrue(doc["selection"] and doc["guides"] and doc["channels"])
        self.assertEqual(len(self.state["sessions"]), 2)
        self.assertTrue(self.state["effect"]["values"])
        self.assertGreater(self.state["clipboard"]["w"], 0)
        self.assertTrue(self.state["overlays"])
        self.assertTrue(self.state["library"]["patterns"])

    def test_shape_matches_golden(self):
        lines = render(self.state, "state") + render(self.catalog, "catalog")
        text = "\n".join(lines) + "\n"
        if os.environ.get("OPENPIXSTUDIO_UPDATE_GOLDEN") == "1":
            GOLDEN.parent.mkdir(exist_ok=True)
            GOLDEN.write_text(text, encoding="utf-8", newline="\n")
        expected = GOLDEN.read_text(encoding="utf-8").splitlines()
        missing = sorted(set(expected) - set(lines))
        extra = sorted(set(lines) - set(expected))
        self.assertFalse(
            missing or extra,
            "A forma do JSON mudou (OPENPIXSTUDIO_UPDATE_GOLDEN=1 regera, depois de atualizar quem lê):\n"
            + "\n".join([f"  - {line}" for line in missing] + [f"  + {line}" for line in extra]))

    def test_detects_renamed_and_retyped_fields(self):
        # o próprio comparador enxerga as duas falhas que o teste existe para pegar
        base = set(render(self.state, "state"))
        renamed = json.loads(json.dumps(self.state))
        renamed["doc"]["layers"][0]["opacidade"] = renamed["doc"]["layers"][0].pop("opacity")
        self.assertNotEqual(set(render(renamed, "state")), base)
        retyped = json.loads(json.dumps(self.state))
        retyped["doc"]["zoom"] = str(retyped["doc"]["zoom"])
        self.assertNotEqual(set(render(retyped, "state")), base)


if __name__ == "__main__":
    unittest.main()
