"""Comandos de seleção: `select.*`.

Selecionar tudo, desmarcar e inverter (repassados ao motor); repetir, aumentar e
selecionar semelhante; formas (retângulo, elipse, polígono), varinha mágica e intervalo
de cores; modificar a seleção, salvar e carregar como máscara e transformá-la pelos
quatro cantos.
"""

from ui.automation.commands.common import KEYS, SELECTION_MODES, SELECTION_MODIFIERS, native_command
from ui.automation.schema import Command, CommandError, Param


def build(session):
    """Os comandos desta família, na ordem do catálogo."""
    group = "seleção"
    yield native_command("select.all", "SELECT_ALL", "Selecionar tudo", group)
    yield native_command("select.none", "DESELECT", "Desmarcar", group)
    yield native_command("select.invert", "SELECT_INVERT", "Inverter seleção", group)
    for command_id, op, label in (("select.reselect", 0, "Selecionar novamente"),
                                  ("select.grow", 1, "Aumentar seleção (cores contíguas)"),
                                  ("select.similar", 2, "Semelhante (cores em todo o documento)")):
        yield Command(command_id, label, lambda s, v, op=op, cid=command_id: s._require(
            s.engine.call("selection_command", op), cid), group=group)
    mode = Param("mode", "enum", "como combina com a seleção atual", default="replace", choices=SELECTION_MODES)

    def marquee(tool_id):
        def run(session, v):
            x, y, w, h = v["x"], v["y"], v["width"], v["height"]
            mods = SELECTION_MODIFIERS[v["mode"]]
            session._with_tool(tool_id, lambda: session._gesture([(x, y), (x + w / 2, y + h / 2), (x + w, y + h)], mods))
            if not session.state()["doc"]["selection"] and v["mode"] != "subtract":
                raise CommandError("a seleção ficou vazia (área fora do documento?)")
        return run

    box = (Param("x", "number", "esquerda", True), Param("y", "number", "topo", True),
           Param("width", "number", "largura", True, minimum=1), Param("height", "number", "altura", True, minimum=1))
    yield Command("select.rect", "Seleção retangular", marquee("marquee_rect"), box + (mode,), group=group)
    yield Command("select.ellipse", "Seleção elíptica", marquee("marquee_ellipse"), box + (mode,), group=group)

    def polygon(session, v):
        points = v["points"]
        if len(points) < 3:
            raise CommandError("`points` precisa de pelo menos 3 vértices")
        mods = SELECTION_MODIFIERS[v["mode"]]

        def draw():
            for index, point in enumerate(points):
                session._gesture([point], mods if index == 0 else 0)
            session.engine.call("key", KEYS["enter"], 0)
        session._with_tool("polygon_lasso", draw)

    yield Command("select.polygon", "Seleção poligonal", polygon, (
        Param("points", "points", "vértices [[x, y], ...]", True), mode), group=group)

    def wand(session, v):
        for key in ("tolerance", "contiguous", "all_layers"):
            if key in v:
                session.engine.call("setting", key, float(v[key]))
        session._with_tool("magic_wand", lambda: session._gesture([(v["x"], v["y"])], SELECTION_MODIFIERS[v["mode"]]))

    yield Command("select.magic_wand", "Varinha mágica", wand, (
        Param("x", "number", "ponto", True), Param("y", "number", "ponto", True),
        Param("tolerance", "int", "tolerância", minimum=0, maximum=255),
        Param("contiguous", "bool", "só cores ligadas ao ponto"),
        Param("all_layers", "bool", "amostrar todas as camadas"), mode), group=group)

    def color_range(session, v):
        kind = ("sampled", "highlights", "midtones", "shadows").index(v["kind"])
        r, g, b = v.get("color") or session.state()["fg"][:3]
        session._require(session.engine.call("select_color_range", kind, r, g, b, v["fuzziness"], int(v["invert"])),
                         "select.color_range")

    yield Command("select.color_range", "Intervalo de cores", color_range, (
        Param("kind", "enum", "o que selecionar", default="sampled",
              choices=("sampled", "highlights", "midtones", "shadows")),
        Param("color", "color", "cor de amostra (padrão: a da frente)"),
        Param("fuzziness", "int", "tolerância", default=40, minimum=0, maximum=200),
        Param("invert", "bool", "inverter", default=False)), group=group)
    operations = ("feather", "expand", "contract", "border", "smooth")
    yield Command("select.modify", "Modificar seleção", lambda s, v: s._require(
        s.engine.call("selection_modify", operations.index(v["operation"]), float(v["amount"])), "select.modify"), (
        Param("operation", "enum", "operação", True, choices=operations),
        Param("amount", "number", "pixels", True, minimum=0, maximum=500)), group=group,
        enabled=lambda state: bool(state["doc"] and state["doc"]["selection"]))
    def save_mask(session, v):
        from PySide6.QtGui import QImage

        state = session._doc()
        doc = state["doc"]
        found = session.engine.selection_mask()
        if found is None:  # sem seleção: tudo editável, máscara toda branca (ou preta, invertida)
            data, width, height = bytes([255]) * (doc["w"] * doc["h"]), doc["w"], doc["h"]
        else:
            data, width, height = found
        if v["invert"]:
            data = bytes(255 - b for b in data)
        path = session._path(v["path"], write=True, extensions={".png"})
        image = QImage(data, width, height, width, QImage.Format.Format_Grayscale8).copy()
        if not image.save(path, "PNG"):
            raise CommandError(f"não foi possível gravar {path}")
        return {"path": path, "width": width, "height": height, "selection": found is not None}

    def load_mask(session, v):
        from PySide6.QtGui import QImage

        doc = session._doc()["doc"]
        path = session._path(v["path"], write=False, extensions={".png", ".jpg", ".jpeg", ".bmp", ".tif", ".tiff"})
        image = QImage(path)
        if image.isNull():
            raise CommandError(f"não foi possível ler a imagem {path}")
        if (image.width(), image.height()) != (doc["w"], doc["h"]):
            raise CommandError(f"a máscara tem {image.width()} × {image.height()} px; o documento tem "
                               f"{doc['w']} × {doc['h']} px")
        if v["source"] == "alpha":
            image = image.convertToFormat(QImage.Format.Format_Alpha8)
        else:
            image = image.convertToFormat(QImage.Format.Format_Grayscale8)
        width, height = image.width(), image.height()
        stride = image.bytesPerLine()
        raw = bytes(image.constBits())
        data = b"".join(raw[row * stride:row * stride + width] for row in range(height))
        if v["invert"]:
            data = bytes(255 - b for b in data)
        mode = SELECTION_MODES.index(v["mode"])
        session._require(session.engine.set_selection_mask(data, width, height, mode), "select.load_mask")
        return {"selection": bool(session.state()["doc"]["selection"])}

    yield Command("select.save_mask", "Gravar a seleção como máscara PNG", save_mask, (
        Param("path", "path", "arquivo .png (tons de cinza do tamanho do documento: branco = selecionado)", True),
        Param("invert", "bool", "gravar invertida (branco = fora da seleção)", default=False)),
        group=group, writes_files=True,
        description="Para geração por IA (preencher/inpainting): exporte a imagem com doc.export e a área com esta máscara.")
    yield Command("select.load_mask", "Seleção a partir de uma máscara", load_mask, (
        Param("path", "path", "imagem do tamanho do documento (branco = selecionado)", True),
        Param("source", "enum", "canal usado como máscara", default="gray", choices=("gray", "alpha")),
        Param("invert", "bool", "inverter a máscara", default=False), mode), group=group,
        description="Recebe máscaras de segmentação (ex.: de um modelo de IA).")
    yield Command("select.transform", "Transformar seleção (quatro cantos)", lambda s, v: s._require(
        s.engine.transform_selection(v["quad"]), "select.transform"), (
        Param("quad", "points", "cantos de destino: sup. esq., sup. dir., inf. dir., inf. esq.", True),), group=group)

    # ---- refinar seleção (especificacao/24) ----
    outputs = ("selection", "layer_mask", "new_layer")

    def refine(session, v):
        if not session._doc()["doc"]["selection"]:
            raise CommandError("não há seleção para refinar")
        options = {key: v[key] for key in ("radius", "smooth", "feather", "contrast", "shift")}
        session._require(session.engine.refine_selection(options, v["sample_all"], outputs.index(v["output"])),
                         "select.refine")

    yield Command("select.refine", "Refinar seleção (borda pela imagem, suavizar, difusão, contraste)", refine, (
        Param("radius", "number", "faixa em volta da borda que segue a imagem (px)", default=0.0, minimum=0, maximum=250),
        Param("smooth", "number", "suavizar o contorno", default=0.0, minimum=0, maximum=100),
        Param("feather", "number", "difusão (px)", default=0.0, minimum=0, maximum=250),
        Param("contrast", "number", "contraste da transição (%)", default=0.0, minimum=0, maximum=100),
        Param("shift", "number", "deslocar a borda (px; + para fora)", default=0.0, minimum=-100, maximum=100),
        Param("sample_all", "bool", "guiar pela imagem composta", default=False),
        Param("output", "enum", "saída", default="selection", choices=outputs)), group=group)
