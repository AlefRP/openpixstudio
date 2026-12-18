"""Comandos de edição: `edit.*`.

Recortar, copiar, colar, apagar a seleção e preencher com a cor de frente ou de fundo
(repassados ao motor), copiar a imagem mesclada, preencher com opções e traçar um contorno.
"""

from ui.automation.commands.common import index_of, native_command
from ui.automation.schema import Command, CommandError, Param


def build(session):
    estado = session.state()
    blend_ids, blend_labels = tuple(estado["blend_ids"]), tuple(estado["blends"])
    """Os comandos desta família, na ordem do catálogo."""
    group = "editar"
    for command_id, name, label in (
        ("edit.cut", "CUT", "Recortar"), ("edit.copy", "COPY", "Copiar"), ("edit.paste", "PASTE", "Colar"),
        ("edit.clear", "CLEAR", "Apagar seleção"), ("edit.fill_foreground", "FILL_FG", "Preencher com a cor da frente"),
        ("edit.fill_background", "FILL_BG", "Preencher com a cor de fundo"),
    ):
        yield native_command(command_id, name, label, group)
    yield Command("edit.copy_merged", "Copiar mesclado", lambda s, v: s.engine.call("copy_merged"), group=group)

    def blend_index(session, value):
        state = session.state()
        return index_of(value, state["blend_ids"], state["blends"], "mode")

    def fill(session, v):
        r, g, b = v.get("color") or session.state()["fg"][:3]
        ok = session.engine.call("fill", r, g, b, float(v["opacity"]), blend_index(session, v["mode"]),
                                 int(v["preserve_alpha"]))
        session._require(ok, "edit.fill")

    def stroke(session, v):
        r, g, b = v.get("color") or session.state()["fg"][:3]
        position = ("inside", "center", "outside").index(v["position"])
        ok = session.engine.call("stroke", r, g, b, float(v["width"]), position, float(v["opacity"]),
                                 blend_index(session, v["mode"]), int(v["preserve_alpha"]))
        session._require(ok, "edit.stroke")

    common = (Param("color", "color", "cor (padrão: a da frente)"),
              Param("opacity", "number", "opacidade de 0 a 1", default=1.0, minimum=0, maximum=1),
              Param("mode", "enum", "modo de mesclagem", default="normal",
                    choices=blend_ids, aliases=blend_labels),
              Param("preserve_alpha", "bool", "só onde já há pixels", default=False))
    yield Command("edit.fill", "Preencher (seleção ou camada)", fill, common, group=group)
    yield Command("edit.stroke", "Contornar a seleção", stroke, (
        Param("width", "number", "largura em pixels", True, minimum=1, maximum=250),
        Param("position", "enum", "posição do traço", default="center", choices=("inside", "center", "outside")),
        *common), group=group)

    # ---- sensível ao conteúdo (especificacao/24) ----
    yield Command("edit.content_fill", "Preencher a seleção pelo conteúdo em volta", lambda s, v: s._require(
        s.engine.content_fill(), "edit.content_fill"), (), group=group)

    def content_scale(session, v):
        state = session._doc()
        bounds = session.engine.layer_content_bounds(state["doc"]["active"])
        if bounds is None:
            raise CommandError("a camada ativa está vazia")
        width, height = v.get("width", bounds[2]), v.get("height", bounds[3])
        session._require(session.engine.content_scale(width, height, v["protect_selection"]), "edit.content_scale")
        return {"bounds": list(session.engine.layer_content_bounds(state["doc"]["active"]) or ())}

    yield Command("edit.content_scale", "Escala sensível ao conteúdo da camada ativa", content_scale, (
        Param("width", "int", "largura nova do conteúdo (até o dobro)", minimum=1, maximum=60000),
        Param("height", "int", "altura nova do conteúdo (até o dobro)", minimum=1, maximum=60000),
        Param("protect_selection", "bool", "as costuras evitam a seleção", default=False)), group=group)
