"""Comandos `effect.<id>`: um para cada ajuste e filtro do catálogo do motor.

`effect_command(effect, run)` monta a descrição do comando (rótulo, grupo e parâmetros)
a partir do catálogo; a sessão aplica os valores com `_apply_effect`. As camadas de
ajuste (layers.py) usam a mesma descrição para conferir os parâmetros.
"""

from ui.automation.commands.common import hex_color
from ui.automation.schema import Command, Param


def build(session):
    """Os comandos desta família, na ordem do catálogo, e a Consulta de cores (.cube)."""
    for effect in session.engine.catalog():
        yield effect_command(effect, lambda session, values, e=effect: session._apply_effect(e, values))
    yield Command("effect.color_lookup", "Consulta de cores (.cube) (Ajustes)", _color_lookup, (
        Param("path", "path", "tabela de cores .cube (3D ou 1D)", True),
        Param("amount", "number", "intensidade (%)", default=100, minimum=0, maximum=100)),
        group="ajuste", description="Aplica uma LUT .cube à camada ativa, respeitando a seleção (especificacao/29).")


def _color_lookup(session, values):
    session._doc()
    path = session._path(values["path"], write=False, extensions={".cube"})
    session._require(session.engine.lut_load(path), f"carregar {path}")
    amount = values.get("amount", 100)
    try:
        session._require(session.engine.lut_apply(amount / 100), "aplicar a consulta de cores")
    finally:
        session.engine.call("lut_clear")
    return {"path": path, "amount": amount}


def effect_command(effect, run):
    """Comando `effect.<id>` a partir da descrição do efeito no catálogo do motor."""
    params = []
    for p in effect["params"]:
        kind = p["type"]
        if kind == "choice":
            choices = tuple(p["choices"].split("|"))
            params.append(Param(p["id"], "enum", p["label"], default=choices[int(p["default"])], choices=choices))
        elif kind == "bool":
            params.append(Param(p["id"], "bool", p["label"], default=bool(p["default"])))
        elif kind == "color":
            params.append(Param(p["id"], "color", p["label"], default=hex_color(((int(p["default"]) >> 16) & 255,
                                                                            (int(p["default"]) >> 8) & 255,
                                                                            int(p["default"]) & 255))))
        else:
            unit = f" ({p['unit']})" if p.get("unit") else ""
            params.append(Param(p["id"], "int" if kind == "int" else "number", p["label"] + unit,
                                default=p["default"], minimum=p["min"], maximum=p["max"]))
    if effect["curves"]:
        params.append(Param("curves", "object",
                            "pontos por canal: {\"rgb\"|\"red\"|\"green\"|\"blue\": [[x, y], ...]} com x e y de 0 a 1"))
    kind = "ajuste" if effect["group"] == 0 else "filtro"
    note = " Usa as cores de frente e de fundo." if effect.get("colors") else ""
    # Os padrões não são enviados: o motor já parte deles (ou dos últimos usados), e só o que vier muda.
    params = tuple(Param(p.name, p.type, p.description, p.required, None, p.minimum, p.maximum, p.choices)
                   for p in params)
    return Command(f"effect.{effect['id']}", f"{effect['label']} ({effect['group_label']})", run, params,
                   group=kind, native=effect["command"], description=f"{kind.capitalize()} do catálogo do motor.{note}")
