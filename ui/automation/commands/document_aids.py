"""O que cerca os pixels sem pintá-los.

Cores de frente e de fundo (`color.*`), tamanho e sobra da imagem (`image.*`), guias
(`guide.*`), canais alfa (`channel.*`), máscara rápida (`mask.*`) e a vista (`view.*`).
"""

from ui.automation.commands.common import MAX_SIDE, SELECTION_MODES, native_command
from ui.automation.schema import Command, CommandError, Param


def build(session):
    """Os comandos desta família, na ordem do catálogo."""
    def colors(session, v):
        if not v:
            raise CommandError("informe `foreground` e/ou `background`")
        for key, target in (("foreground", 0), ("background", 1)):
            if key in v:
                session.engine.call("color", target, *v[key])

    yield Command("color.set", "Cores de frente e de fundo", colors, (
        Param("foreground", "color", "cor da frente"), Param("background", "color", "cor de fundo")),
        group="cor", needs_document=False)
    yield Command("color.swap", "Trocar frente e fundo", lambda s, v: s.engine.call("key", ord("X"), 0),
                  group="cor", needs_document=False)
    yield Command("color.reset", "Cores padrão (preto e branco)", lambda s, v: s.engine.call("key", ord("D"), 0),
                  group="cor", needs_document=False)

    group = "imagem"
    size = (Param("width", "int", "largura", True, minimum=1, maximum=MAX_SIDE),
            Param("height", "int", "altura", True, minimum=1, maximum=MAX_SIDE))
    yield Command("image.resize", "Tamanho da imagem (reamostra)", lambda s, v: s.engine.call(
        "resize", v["width"], v["height"], 0), size, group=group)
    yield Command("image.canvas_size", "Tamanho da tela (sem reamostrar)", lambda s, v: s.engine.call(
        "resize", v["width"], v["height"], 1), size, group=group)
    for command_id, name, label in (
        ("image.rotate_cw", "ROTATE_CW", "Girar 90° horário"), ("image.rotate_ccw", "ROTATE_CCW", "Girar 90° anti-horário"),
        ("image.rotate_180", "ROTATE_180", "Girar 180°"), ("image.flip_horizontal", "FLIP_H", "Espelhar na horizontal"),
        ("image.flip_vertical", "FLIP_V", "Espelhar na vertical"), ("image.crop_to_selection", "CROP_SELECTION", "Cortar para a seleção"),
        ("image.flatten", "FLATTEN", "Achatar imagem"),
    ):
        yield native_command(command_id, name, label, group)

    def trim(session, v):
        basis = ("transparent", "top_left", "bottom_right").index(v["basis"])
        sides = sum(bit for key, bit in (("top", 1), ("bottom", 2), ("left", 4), ("right", 8)) if v[key])
        if not sides:
            raise CommandError("escolha ao menos um lado")
        session._require(session.engine.call("trim", basis, sides), "image.trim")

    yield Command("image.trim", "Aparar bordas", trim, (
        Param("basis", "enum", "o que aparar", default="transparent", choices=("transparent", "top_left", "bottom_right")),
        *(Param(side, "bool", f"aparar {label}", default=True)
          for side, label in (("top", "em cima"), ("bottom", "embaixo"), ("left", "à esquerda"), ("right", "à direita")))),
        group=group)
    yield Command("image.reveal_all", "Revelar tudo", lambda s, v: s._require(
        s.engine.call("reveal_all"), "image.reveal_all"), group=group)

    group = "guias"
    yield Command("guide.add", "Nova guia", lambda s, v: s._require(s.engine.call(
        "guide", 0, -1, int(v["orientation"] == "vertical"), float(v["position"])), "guide.add"), (
        Param("orientation", "enum", "direção", True, choices=("vertical", "horizontal")),
        Param("position", "number", "posição em pixels", True, minimum=-MAX_SIDE, maximum=MAX_SIDE * 2)), group=group)
    yield Command("guide.move", "Mover guia", lambda s, v: s._require(s.engine.call(
        "guide", 1, v["index"], 0, float(v["position"])), "guide.move"), (
        Param("index", "int", "guia", True, minimum=0),
        Param("position", "number", "posição", True, minimum=-MAX_SIDE, maximum=MAX_SIDE * 2)), group=group)
    yield Command("guide.remove", "Remover guia", lambda s, v: s._require(s.engine.call(
        "guide", 2, v["index"], 0, 0.0), "guide.remove"), (Param("index", "int", "guia", True, minimum=0),), group=group)
    yield Command("guide.clear", "Limpar guias", lambda s, v: s._require(s.engine.call(
        "guide", 3, -1, 0, 0.0), "guide.clear"), group=group)

    group = "canais"
    mode = Param("mode", "enum", "como combina", default="replace", choices=SELECTION_MODES)
    yield Command("channel.save", "Salvar seleção em canal", lambda s, v: s._require(s.engine.call(
        "channel", 0, v.get("index", -1), SELECTION_MODES.index(v["mode"]) if "index" in v else 0, 0,
        v.get("name", "")), "channel.save"), (
        Param("name", "string", "nome do canal novo"),
        Param("index", "int", "canal existente a combinar (padrão: cria um novo)", minimum=0), mode), group=group,
        enabled=lambda state: bool(state["doc"] and state["doc"]["selection"]))
    yield Command("channel.load", "Carregar canal como seleção", lambda s, v: s._require(s.engine.call(
        "channel", 1, v["index"], SELECTION_MODES.index(v["mode"]), int(v["invert"]), None), "channel.load"), (
        Param("index", "int", "canal", True, minimum=0), mode, Param("invert", "bool", "inverter", default=False)),
        group=group)
    yield Command("channel.delete", "Excluir canal", lambda s, v: s._require(s.engine.call(
        "channel", 2, v["index"], 0, 0, None), "channel.delete"), (Param("index", "int", "canal", True, minimum=0),),
        group=group)
    yield Command("channel.rename", "Renomear canal", lambda s, v: s._require(s.engine.call(
        "channel", 3, v["index"], 0, 0, v["name"]), "channel.rename"), (
        Param("index", "int", "canal", True, minimum=0), Param("name", "string", "nome", True)), group=group)
    yield Command("mask.quick", "Máscara rápida", lambda s, v: s._require(s.engine.call(
        "quick_mask", int(v["on"])), "mask.quick"), (Param("on", "bool", "ligar", True),), group=group)
    yield Command("mask.paint_target", "Pintar nos pixels ou na máscara", lambda s, v: s._require(s.engine.call(
        "paint_target", ("pixels", "mask").index(v["target"])), "mask.paint_target"), (
        Param("target", "enum", "alvo", True, choices=("pixels", "mask")),), group=group)

    group = "exibir"
    for command_id, name, label in (("view.zoom_in", "ZOOM_IN", "Aproximar"), ("view.zoom_out", "ZOOM_OUT", "Afastar"),
                                    ("view.zoom_fit", "ZOOM_FIT", "Ajustar à janela"),
                                    ("view.zoom_actual", "ZOOM_ACTUAL", "Tamanho real (100%)")):
        yield native_command(command_id, name, label, group)

    def view(session, v):
        doc = session._doc()["doc"]
        zoom = float(v.get("zoom", 0.0))
        center = v.get("center") or [doc["w"] / 2, doc["h"] / 2]
        session.engine.call("view", zoom, float(center[0]), float(center[1]))
        doc = session.state()["doc"]
        return {"zoom": doc["zoom"]}

    yield Command("view.set", "Zoom e centro da vista", view, (
        Param("zoom", "number", "zoom (1 = 100%)", minimum=0.01, maximum=32),
        Param("center", "point", "ponto da imagem no centro da área [x, y]")), group=group,
        description="Com --bridge mexe na janela aberta (o Navegador faz o mesmo).")
