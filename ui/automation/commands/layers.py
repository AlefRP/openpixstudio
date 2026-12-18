"""Comandos de camada: `layer.*`.

Criar, escolher e ordenar camadas, mudar propriedades, colocar uma imagem, mesclar,
achatar e rasterizar; alinhar, distribuir, transformar, recortar (máscara de recorte),
vincular e mover para um grupo; máscara de camada, texto e camadas de preenchimento
e de ajuste.
"""

from ui.automation.commands.common import EXPORT_EXTENSIONS, GRADIENT_ALIASES, MAX_SIDE, OPEN_EXTENSIONS, hex_color, index_of, native_command
from ui.automation.commands.effects import effect_command
from ui.automation.schema import Command, CommandError, Param, validate
from ui.native import (
    CMD,
    GRADIENT_IDS,
    LAYERS_ALIGN,
    LAYERS_DELETE,
    LAYERS_DISTRIBUTE,
    LAYERS_LINK,
    LAYERS_UNLINK,
    LAYER_BLEND,
    LAYER_LOCKED,
    LAYER_OPACITY,
    LAYER_PICK_TOGGLE,
    LAYER_RENAME,
    LAYER_SELECT,
    LAYER_VISIBLE,
    LIQUIFY_MAX_SIZE,
    LIQUIFY_TOOLS,
    STYLE_KINDS,
)


def _close(a, b):
    """Igualdade com folga de float32 (o estilo passa pela ABI como float)."""
    if isinstance(a, dict):
        return isinstance(b, dict) and a.keys() == b.keys() and all(_close(a[k], b[k]) for k in a)
    if isinstance(a, (list, tuple)):
        return isinstance(b, (list, tuple)) and len(a) == len(b) and all(map(_close, a, b))
    return abs(float(a) - float(b)) <= 1e-4 * max(1.0, abs(float(a)))


def _style_active(style):
    return (any(fx["enabled"] for fx in style["effects"].values()) or style["fill_opacity"] < 1.0
            or style["blend_if"] != [[0, 0, 255, 255], [0, 0, 255, 255]])


PATH_RULES = ("nonzero", "evenodd")


def path_values(spec):
    """Caminho em JSON → forma serializada de px_path.h (especificacao/26).

    `{"rule": "nonzero"|"evenodd", "subpaths": [{"closed": true, "points": [[x, y] | [x, y, in_x, in_y,
    out_x, out_y], ...]}]}`; ponto com 2 números é canto (alças na âncora). O motor valida de novo."""
    rule = spec.get("rule", "nonzero")
    subpaths = spec.get("subpaths")
    if rule not in PATH_RULES:
        raise CommandError("caminho: `rule` é nonzero ou evenodd")
    if not isinstance(subpaths, list) or not subpaths:
        raise CommandError("caminho: `subpaths` precisa de pelo menos um subcaminho")
    values = [float(PATH_RULES.index(rule)), float(len(subpaths))]
    for sub in subpaths:
        points = sub.get("points") if isinstance(sub, dict) else None
        if not isinstance(points, list) or not points:
            raise CommandError("caminho: cada subcaminho precisa de `points`")
        values += [1.0 if sub.get("closed", True) else 0.0, float(len(points))]
        for point in points:
            if not isinstance(point, (list, tuple)) or len(point) not in (2, 6) or not all(
                    isinstance(c, (int, float)) and not isinstance(c, bool) for c in point):
                raise CommandError("caminho: ponto é [x, y] ou [x, y, in_x, in_y, out_x, out_y]")
            values += [float(c) for c in (point if len(point) == 6 else (*point, *point, *point))]
    return values


def path_spec(values):
    """Forma serializada → JSON (inverso de path_values; cantos saem como [x, y])."""
    subpaths, at = [], 2
    for _ in range(int(values[1])):
        closed, count = bool(values[at]), int(values[at + 1])
        points = []
        for i in range(count):
            p = [round(c, 4) for c in values[at + 2 + i * 6:at + 8 + i * 6]]
            points.append(p[:2] if p[2:4] == p[:2] and p[4:6] == p[:2] else p)
        subpaths.append({"closed": closed, "points": points})
        at += 2 + count * 6
    return {"rule": PATH_RULES[int(values[0])], "subpaths": subpaths}


def build(session):
    estado = session.state()
    blend_ids, blend_labels = tuple(estado["blend_ids"]), tuple(estado["blends"])
    """Os comandos desta família, na ordem do catálogo."""
    group = "camada"
    for command_id, name, label in (
        ("layer.duplicate", "LAYER_DUPLICATE", "Duplicar camada"), ("layer.delete", "LAYER_DELETE", "Excluir camada"),
        ("layer.raise", "LAYER_RAISE", "Subir camada"), ("layer.lower", "LAYER_LOWER", "Descer camada"),
        ("layer.merge_down", "LAYER_MERGE_DOWN", "Mesclar abaixo"),
    ):
        yield native_command(command_id, name, label, group)

    def active_index(session, v):
        state = session._doc()
        index = v.get("index", state["doc"]["active"])
        if not 0 <= index < len(state["doc"]["layers"]):
            raise CommandError(f"`index` fora das camadas (0..{len(state['doc']['layers']) - 1})")
        return index

    def new(session, v):
        session.engine.call("command", CMD["LAYER_NEW"])
        if v.get("name"):
            session.engine.call("layer", session.state()["doc"]["active"], LAYER_RENAME, 0.0, v["name"])
        return {"index": session.state()["doc"]["active"]}

    def select(session, v):
        if ("index" in v) == ("name" in v):
            raise CommandError("informe `index` ou `name`")
        layers = session._doc()["doc"]["layers"]
        if "name" in v:
            matches = [i for i, layer in enumerate(layers) if layer["name"] == v["name"]]
            if not matches:
                raise CommandError(f"nenhuma camada chamada {v['name']!r}")
            index = matches[-1]  # a de cima, como na lista de camadas
        else:
            index = active_index(session, v)
        session.engine.call("layer", index, LAYER_SELECT, 0.0, None)
        return {"index": index}

    def set_props(session, v):
        index = active_index(session, v)
        state = session.state()
        blend = index_of(v["blend"], state["blend_ids"], state["blends"], "blend") if "blend" in v else 0
        for key, op, value in (("visible", LAYER_VISIBLE, lambda x: float(x)),
                               ("locked", LAYER_LOCKED, lambda x: float(x)),
                               ("opacity", LAYER_OPACITY, float),
                               ("blend", LAYER_BLEND, lambda _x: float(blend))):
            if key in v:
                session.engine.call("layer", index, op, value(v[key]), None)
        if "name" in v:
            if not v["name"].strip():
                raise CommandError("`name` vazio")
            session.engine.call("layer", index, LAYER_RENAME, 0.0, v["name"].strip())

    yield Command("layer.new", "Nova camada", new, (Param("name", "string", "nome"),), group=group,
                  native=CMD["LAYER_NEW"])
    yield Command("layer.select", "Selecionar camada", select, (
        Param("index", "int", "posição (0 = a de baixo)", minimum=0), Param("name", "string", "nome")), group=group)
    yield Command("layer.set", "Propriedades da camada", set_props, (
        Param("index", "int", "camada (padrão: a ativa)", minimum=0), Param("name", "string", "novo nome"),
        Param("visible", "bool", "visível"), Param("locked", "bool", "bloqueada"),
        Param("opacity", "number", "opacidade de 0 a 1", minimum=0, maximum=1),
        Param("blend", "enum", "modo de mesclagem", choices=blend_ids, aliases=blend_labels)), group=group)
    def place(session, v):
        path = session._path(v["path"], write=False, extensions=OPEN_EXTENSIONS)
        center = "x" not in v and "y" not in v
        ok = session.engine.place(path, v.get("x", 0), v.get("y", 0), center)
        session._require(ok, f"colocar {path}")
        layer = session.state()["doc"]["layers"][session.state()["doc"]["active"]]
        return {"index": session.state()["doc"]["active"], "bounds": [layer["x"], layer["y"], layer["w"], layer["h"]]}

    yield Command("layer.place", "Colocar imagem como camada", place, (
        Param("path", "path", "imagem ou projeto (achatado numa camada)", True),
        Param("x", "int", "esquerda (sem x e y: centralizada)", minimum=-MAX_SIDE * 4, maximum=MAX_SIDE * 4),
        Param("y", "int", "topo", minimum=-MAX_SIDE * 4, maximum=MAX_SIDE * 4)), group=group,
        description="Traz um resultado externo (ex.: imagem gerada por IA) para uma camada nova acima da ativa.")
    yield Command("layer.merge_visible", "Mesclar visíveis",
                  lambda s, v: s._require(s.engine.call("layer_merge_visible"), "layer.merge_visible"), group=group)
    yield Command("layer.rasterize", "Rasterizar camada",
                  lambda s, v: s._require(s.engine.call("layer_rasterize"), "layer.rasterize"), group=group)
    # objeto inteligente (especificacao/32)
    yield Command("layer.to_smart", "Converter em objeto inteligente",
                  lambda s, v: s._require(s.engine.layer_to_smart(), "layer.to_smart"), group=group,
                  description="Guarda os pixels da camada ativa como original: escalar, girar e distorcer partem dele.")

    def smart_replace(session, v):
        path = session._path(v["path"], write=False, extensions=OPEN_EXTENSIONS)
        session._require(session.engine.smart_replace(path), f"substituir conteúdo por {path}")
        layer = session.state()["doc"]["layers"][session.state()["doc"]["active"]]
        return {"bounds": [layer["x"], layer["y"], layer["w"], layer["h"]], "size": layer.get("smart_size")}

    def smart_export(session, v):
        path = session._path(v["path"], write=True, extensions=EXPORT_EXTENSIONS)
        session._require(session.engine.smart_export(path), f"exportar conteúdo para {path}")
        return {"path": str(path)}

    yield Command("smart.replace", "Substituir conteúdo do objeto inteligente", smart_replace, (
        Param("path", "path", "imagem ou projeto (achatado)", True),), group=group,
        description="O novo conteúdo fica no mesmo lugar, com a mesma escala, rotação e perspectiva.")
    yield Command("smart.export", "Exportar conteúdo do objeto inteligente", smart_export, (
        Param("path", "path", "arquivo de imagem (formato pela extensão)", True),), group=group)
    yield native_command("layer.flip_horizontal", "LAYER_FLIP_H", "Espelhar camada na horizontal", group)
    yield native_command("layer.flip_vertical", "LAYER_FLIP_V", "Espelhar camada na vertical", group)
    aligns = ("left", "hcenter", "right", "top", "vcenter", "bottom")
    yield Command("layer.align", "Alinhar camada à seleção ou ao documento", lambda s, v: s._require(
        s.engine.call("layer_align", aligns.index(v["how"])), "layer.align"), (
        Param("how", "enum", "alinhamento", True, choices=aligns),), group=group)
    yield Command("layer.transform", "Transformar camada (escala, giro, deslocamento)", lambda s, v: s._require(
        s.engine.call("transform", float(v["scale_x"]), float(v["scale_y"]), float(v["angle"]), v["dx"], v["dy"]),
        "layer.transform"), (
        Param("scale_x", "number", "escala horizontal (1 = igual)", default=1.0, minimum=0.001, maximum=100),
        Param("scale_y", "number", "escala vertical", default=1.0, minimum=0.001, maximum=100),
        Param("angle", "number", "giro em graus", default=0.0, minimum=-360, maximum=360),
        Param("dx", "int", "deslocamento horizontal", default=0, minimum=-MAX_SIDE * 4, maximum=MAX_SIDE * 4),
        Param("dy", "int", "deslocamento vertical", default=0, minimum=-MAX_SIDE * 4, maximum=MAX_SIDE * 4)),
        group=group)
    yield Command("layer.transform_quad", "Distorcer/perspectiva (quatro cantos)", lambda s, v: s._require(
        s.engine.transform_quad(v["quad"]), "layer.transform_quad"), (
        Param("quad", "points", "cantos de destino: sup. esq., sup. dir., inf. dir., inf. esq.", True),), group=group)
    yield Command("layer.clip", "Máscara de recorte", lambda s, v: s._require(
        s.engine.call("layer_clip", active_index(s, v), int(v["clipped"])), "layer.clip"), (
        Param("index", "int", "camada (padrão: a ativa)", minimum=0),
        Param("clipped", "bool", "recortar pela camada de baixo", default=True)), group=group)
    # várias camadas (especificacao/21): a escolha fica no motor, fora do histórico
    def pick(session, v):
        layers = session._doc()["doc"]["layers"]
        indices = v["indices"]
        for index in indices:
            if index >= len(layers):
                raise CommandError(f"`indices` tem posição fora das camadas (0..{len(layers) - 1}): {index}")
        session.engine.call("layer", indices[0], LAYER_SELECT, 0.0, None)
        for index in indices[1:]:
            if not session.state()["doc"]["layers"][index].get("picked"):
                session.engine.call("layer", index, LAYER_PICK_TOGGLE, 0.0, None)
        if v.get("active") is not None:
            active = v["active"]
            if active not in indices:
                raise CommandError("`active` precisa estar em `indices`")
            state = session.state()["doc"]
            if state["active"] != active:  # tirar e devolver: a camada volta como ativa
                session.engine.call("layer", active, LAYER_PICK_TOGGLE, 0.0, None)
                session.engine.call("layer", active, LAYER_PICK_TOGGLE, 0.0, None)
        doc = session.state()["doc"]
        return {"picked": [i for i, layer in enumerate(doc["layers"]) if layer.get("picked")],
                "active": doc["active"]}

    yield Command("layer.pick", "Escolher várias camadas", pick, (
        Param("indices", "ints", "posições das camadas (a 1ª vira a ativa, salvo `active`)", True, minimum=0),
        Param("active", "int", "qual das escolhidas fica ativa", minimum=0)), group=group,
        description="Como Ctrl+clique no painel Camadas: depois use layer.link, layer.align_picked, "
                    "layer.distribute ou layer.delete_picked.")
    yield Command("layer.link", "Vincular camadas escolhidas", lambda s, v: s._require(
        s.engine.call("layers", LAYERS_LINK, 0), "layer.link"), group=group,
        description="Camadas vinculadas andam juntas no Mover e nas setas.")
    yield Command("layer.unlink", "Desvincular camadas escolhidas", lambda s, v: s._require(
        s.engine.call("layers", LAYERS_UNLINK, 0), "layer.unlink"), group=group)
    yield Command("layer.align_picked", "Alinhar camadas escolhidas", lambda s, v: s._require(
        s.engine.call("layers", LAYERS_ALIGN, aligns.index(v["how"])), "layer.align_picked"), (
        Param("how", "enum", "borda ou centro comum", True, choices=aligns),), group=group)
    yield Command("layer.distribute", "Distribuir camadas escolhidas", lambda s, v: s._require(
        s.engine.call("layers", LAYERS_DISTRIBUTE, aligns.index(v["how"])), "layer.distribute"), (
        Param("how", "enum", "borda ou centro distribuído (três camadas ou mais)", True, choices=aligns),),
        group=group)
    yield Command("layer.delete_picked", "Excluir camadas escolhidas", lambda s, v: s._require(
        s.engine.call("layers", LAYERS_DELETE, 0), "layer.delete_picked"), group=group)
    for command_id, op, label in (("layer.group", 0, "Agrupar camada"), ("layer.ungroup", 1, "Desagrupar"),
                                  ("layer.move_out_of_group", 3, "Retirar do grupo")):
        yield Command(command_id, label, lambda s, v, op=op, cid=command_id: s._require(
            s.engine.call("group", op, -1), cid), group=group)
    yield Command("layer.move_into_group", "Mover para grupo", lambda s, v: s._require(
        s.engine.call("group", 2, v["group"]), "layer.move_into_group"), (
        Param("group", "int", "posição da camada de grupo", True, minimum=0),), group=group)

    mask_ops = ("add", "remove", "apply", "invert", "enable", "disable", "fill", "to_selection")

    def mask(session, v):
        op = v["operation"]
        if op == "add":
            code, value = 0, ("reveal_all", "hide_all", "from_selection").index(v.get("mode", "reveal_all"))
        elif op in ("enable", "disable"):
            code, value = 4, int(op == "enable")
        elif op == "fill":
            if "value" not in v:
                raise CommandError("`fill` precisa de `value` (0 = esconde, 255 = mostra)")
            code, value = 5, v["value"]
        else:
            code, value = {"remove": 1, "apply": 2, "invert": 3, "to_selection": 6}[op], 0
        session._require(session.engine.call("layer_mask", code, value), f"layer.mask {op}")

    yield Command("layer.mask", "Máscara de camada", mask, (
        Param("operation", "enum", "operação", True, choices=mask_ops),
        Param("mode", "enum", "ao adicionar", choices=("reveal_all", "hide_all", "from_selection")),
        Param("value", "int", "tom ao preencher a máscara", minimum=0, maximum=255)), group=group)

    def text(session, v):
        from ui.components.text_render import DEFAULTS, render_text, text_layer_name

        session._ensure_gui()
        spec = {**DEFAULTS, "text": v["text"], "family": v["family"], "size": v["size"], "bold": v["bold"],
                "italic": v["italic"], "color": hex_color(v.get("color") or session.state()["fg"]),
                "align": ("left", "center", "right").index(v["align"])}
        rendered = render_text(spec)
        if rendered is None:
            raise CommandError("`text` vazio")
        rgba, width, height = rendered
        doc = session._doc()["doc"]
        x = v.get("x", (doc["w"] - width) // 2)
        y = v.get("y", (doc["h"] - height) // 2)
        index = v.get("index", -1)
        ok = session.engine.put_text_layer(index, rgba, width, height, x, y, text_layer_name(spec), spec)
        session._require(ok, "layer.text")
        return {"index": session.state()["doc"]["active"], "width": width, "height": height}

    yield Command("layer.text", "Camada de texto", text, (
        Param("text", "string", "texto (aceita várias linhas)", True),
        Param("x", "int", "esquerda (padrão: centralizado)"), Param("y", "int", "topo (padrão: centralizado)"),
        Param("size", "int", "tamanho em pixels", default=72, minimum=4, maximum=2000),
        Param("family", "string", "fonte instalada", default="Segoe UI"),
        Param("bold", "bool", "negrito", default=False), Param("italic", "bool", "itálico", default=False),
        Param("color", "color", "cor (padrão: a da frente)"),
        Param("align", "enum", "alinhamento", default="left", choices=("left", "center", "right")),
        Param("index", "int", "camada de texto a substituir (padrão: cria uma nova)", minimum=0)), group=group)

    def fill_layer(session, v):
        kind = ("solid", "gradient", "pattern").index(v["kind"])
        if kind == 2:
            patterns = session.state()["library"]["patterns"]
            if not patterns:
                raise CommandError("a biblioteca de padrões está vazia: defina um padrão antes (Editar > Definir padrão)")
            if v.get("pattern", 0) >= len(patterns):
                raise CommandError(f"`pattern` fora da biblioteca (0..{len(patterns) - 1})")
        spec = session.engine.fill_default(kind)
        if "pattern" in v:
            spec["pattern_index"] = v["pattern"]
        for key in ("color", "color2"):
            if key in v:
                spec[key] = [c / 255 for c in v[key]] + [1.0]
        if "gradient" in v:
            spec["gradient"] = index_of(v["gradient"], GRADIENT_IDS, GRADIENT_ALIASES, "gradient")
        for key in ("angle", "scale", "reverse"):
            if key in v:
                spec[key] = v[key]
        session._require(session.engine.set_fill_layer(-1, spec), "layer.new_fill")
        return {"index": session.state()["doc"]["active"]}

    yield Command("layer.new_fill", "Nova camada de preenchimento", fill_layer, (
        Param("kind", "enum", "cor sólida, degradê ou padrão", default="solid",
              choices=("solid", "gradient", "pattern")),
        Param("pattern", "int", "padrão da biblioteca (padrão: o do carimbo de padrão)", minimum=0),
        Param("color", "color", "cor (padrão: a da frente)"), Param("color2", "color", "segunda cor do degradê"),
        Param("gradient", "enum", "tipo de degradê", choices=GRADIENT_IDS, aliases=GRADIENT_ALIASES),
        Param("angle", "number", "ângulo do degradê", minimum=-360, maximum=360),
        Param("scale", "number", "escala do degradê (%)", minimum=10, maximum=1000),
        Param("reverse", "bool", "inverter o degradê")), group=group)

    adjustments = [e for e in session.engine.catalog() if e["group"] == 0]

    def adjustment(session, v):
        effect = next(e for e in adjustments if e["id"] == v["effect"])
        values = validate(effect_command(effect, None), v.get("params") or {})
        session._require(session.engine.call("adjustment_begin", effect["kind"], 0), "layer.new_adjustment")
        session._apply_effect_values(effect, values)
        return {"index": session.state()["doc"]["active"]}

    yield Command("layer.new_adjustment", "Nova camada de ajuste", adjustment, (
        Param("effect", "enum", "ajuste", True, choices=tuple(e["id"] for e in adjustments)),
        Param("params", "object", "parâmetros do ajuste (os mesmos de effect.<id>)")), group=group)

    # ---- estilos de camada (especificacao/23) ----
    style_variants = {
        "inner_glow": ("edge", "center"), "bevel": ("inner", "outer", "emboss", "pillow"),
        "stroke": ("outside", "inside", "center"),
        "gradient_overlay": GRADIENT_IDS,
    }

    def style(session, v):
        index = active_index(session, v)
        current, _ = session.engine.layer_style(index)
        if current is None:
            raise CommandError("camada inexistente")
        if "fill_opacity" in v:
            current["fill_opacity"] = v["fill_opacity"]
        for key, row in (("blend_if_self", 0), ("blend_if_below", 1)):
            if key in v:
                values = v[key]
                if len(values) != 4 or values[0] > values[1] or values[2] > values[3]:
                    raise CommandError(f"`{key}` precisa de [preto_de, preto_até, branco_de, branco_até] em ordem")
                current["blend_if"][row] = list(values)
        fields = ("mode", "opacity", "color", "color2", "angle", "distance", "spread", "size", "variant", "depth",
                  "altitude", "opacity2", "mode2", "invert", "soften")
        if "effect" not in v:
            if any(f in v for f in fields + ("enabled",)):
                raise CommandError("os campos de efeito precisam de `effect`")
        else:
            kind = v["effect"]
            fx = current["effects"][kind]
            fx["enabled"] = v.get("enabled", True)
            state = session.state()
            for key, target in (("mode", "blend"), ("mode2", "blend2")):
                if key in v:
                    fx[target] = index_of(v[key], state["blend_ids"], state["blends"], key)
            if "variant" in v:
                choices = style_variants.get(kind, ())
                if not choices:
                    raise CommandError(f"`variant` de {kind}: use um de: (nenhuma)")
                apelidos = GRADIENT_ALIASES if kind == "gradient_overlay" else choices
                fx["variant"] = index_of(v["variant"], choices, apelidos, "variant")
            for key in ("opacity", "angle", "distance", "spread", "size", "depth", "altitude", "opacity2",
                        "invert", "soften"):
                if key in v:
                    fx[key] = v[key]
            for key in ("color", "color2"):
                if key in v:
                    fx[key] = list(v[key])
        layer = session.state()["doc"]["layers"][index]
        if layer.get("kind", 0) == 2:
            raise CommandError("camadas de ajuste não têm estilo")
        if layer.get("effective_locked", layer["locked"]):
            raise CommandError(f"a camada {layer['name']!r} está bloqueada")
        changed = session.engine.set_layer_style(index, current)
        after, styled = session.engine.layer_style(index)
        if not changed and (_style_active(current) or styled) and not _close(after, current):
            raise CommandError("o motor recusou o estilo: confira as faixas (escala do degradê: 10 a 150)")
        return {"index": index, "changed": changed, "style": styled}

    yield Command("layer.style", "Estilo de camada (um efeito por chamada)", style, (
        Param("index", "int", "camada (padrão: a ativa)", minimum=0),
        Param("effect", "enum", "efeito a ligar ou ajustar", choices=STYLE_KINDS),
        Param("enabled", "bool", "liga (padrão) ou desliga o efeito"),
        Param("mode", "enum", "modo de mesclagem do efeito (luz, no chanfro)",
              choices=blend_ids, aliases=blend_labels),
        Param("opacity", "number", "opacidade do efeito (luz, no chanfro)", minimum=0, maximum=1),
        Param("color", "color", "cor (luz no chanfro; inicial no degradê)"),
        Param("color2", "color", "sombra do chanfro; cor final do degradê"),
        Param("mode2", "enum", "modo da sombra do chanfro", choices=blend_ids, aliases=blend_labels),
        Param("opacity2", "number", "opacidade da sombra do chanfro", minimum=0, maximum=1),
        Param("angle", "number", "ângulo da luz em graus", minimum=-360, maximum=360),
        Param("distance", "number", "distância em px (sombras e cetim)", minimum=0, maximum=1000),
        Param("spread", "number", "espalhar ou contrair, 0..1", minimum=0, maximum=1),
        Param("size", "number", "tamanho em px (escala em % no degradê)", minimum=0, maximum=250),
        Param("variant", "string", "glow: edge|center; bevel: inner|outer|emboss|pillow; "
                                   "stroke: outside|inside|center; degradê: o tipo"),
        Param("depth", "number", "profundidade do chanfro (1 = 100 %)", minimum=0.01, maximum=10),
        Param("altitude", "number", "altitude da luz do chanfro em graus", minimum=0, maximum=90),
        Param("soften", "number", "suavizar o chanfro em px", minimum=0, maximum=16),
        Param("invert", "bool", "chanfro para baixo, cetim invertido ou degradê reverso"),
        Param("fill_opacity", "number", "opacidade do preenchimento, 0..1", minimum=0, maximum=1),
        Param("blend_if_self", "ints", "faixas desta camada [preto de, até, branco de, até]", minimum=0, maximum=255),
        Param("blend_if_below", "ints", "faixas da camada de baixo", minimum=0, maximum=255)), group=group)

    yield Command("layer.style_clear", "Limpar estilo de camada", lambda s, v: s._require(
        s.engine.set_layer_style(active_index(s, v), None), "layer.style_clear"), (
        Param("index", "int", "camada (padrão: a ativa)", minimum=0),), group=group)
    yield Command("layer.style_bake", "Rasterizar estilo de camada", lambda s, v: s._require(
        s.engine.bake_layer_style(active_index(s, v)), "layer.style_bake"), (
        Param("index", "int", "camada (padrão: a ativa)", minimum=0),), group=group)

    def liquify(session, v):
        """Abre o Liquefazer na camada ativa, passa o traço e grava um estado (especificacao/25)."""
        session._doc()
        area = session.engine.liquify_begin()
        session._require(area is not None, "layer.liquify")
        committed = False
        try:
            brush = {key: v[key] for key in ("size", "pressure", "density")}
            brush["pressure"] /= 100.0
            brush["density"] /= 100.0
            points = [(x - area[0], y - area[1]) for x, y in v["points"]]
            segments = list(zip(points, points[1:])) or [(points[0], points[0])]
            for _ in range(v["repeat"]):
                for (x0, y0), (x1, y1) in segments:
                    session.engine.liquify_stroke(v["tool"], brush, x0, y0, x1, y1)
            committed = session.engine.liquify_end(True)
        finally:
            if not committed:
                session.engine.liquify_end(False)
        if not committed:
            raise CommandError("layer.liquify: o traço não mudou a camada (fora dela, pressão 0 "
                               "ou empurrar sem movimento?)")

    def shape(session, v):
        """Nova camada de forma (especificacao/26): preenchimento de cor recortado por um caminho."""
        session._doc()
        kind = v["kind"]
        if kind == "path":
            if "path" not in v:
                raise CommandError("layer.shape: kind=path precisa de path={rule, subpaths}")
            params = path_values(v["path"])
        elif kind == "line":
            points = v.get("points") or []
            if len(points) != 2:
                raise CommandError("layer.shape: a linha precisa de points=[[x0, y0], [x1, y1]]")
            params = [*points[0], *points[1], v["line_width"]]
        elif kind == "polygon":
            if "x" not in v or "y" not in v or "radius" not in v:
                raise CommandError("layer.shape: o polígono precisa de x, y (centro) e radius")
            params = [v["x"], v["y"], v["radius"], v["sides"], v["star"] / 100.0, v["angle"]]
        else:
            if any(key not in v for key in ("x", "y", "width", "height")):
                raise CommandError(f"layer.shape: {kind} precisa de x, y, width e height")
            params = [v["x"], v["y"], v["width"], v["height"]]
            if kind == "rect":
                params.append(v.get("radius", 0.0))
        r, g, b = v.get("color") or session.state()["fg"][:3]
        color = (r / 255.0, g / 255.0, b / 255.0, float(v["opacity"]))
        index = session.engine.shape_add(kind, params, color, v.get("name", ""))
        if index is None:
            raise CommandError("layer.shape: medidas inválidas ou camada bloqueada")
        return {"index": index}

    yield Command("layer.shape", "Nova camada de forma (retângulo, elipse, polígono ou linha)", shape, (
        Param("kind", "enum", "rect, ellipse, polygon, line ou path", default="rect",
              choices=("rect", "ellipse", "polygon", "line", "path")),
        Param("x", "number", "esquerda (rect/ellipse) ou centro x (polygon)"),
        Param("y", "number", "topo (rect/ellipse) ou centro y (polygon)"),
        Param("width", "number", "largura (rect/ellipse)", minimum=0),
        Param("height", "number", "altura (rect/ellipse)", minimum=0),
        Param("radius", "number", "raio do canto (rect) ou do polígono", minimum=0),
        Param("sides", "int", "lados do polígono", default=5, minimum=3, maximum=100),
        Param("star", "number", "recuo das pontas da estrela (%), 0 = polígono", default=0.0, minimum=0, maximum=99),
        Param("angle", "number", "giro do polígono em graus, 0 = ponta para cima", default=0.0),
        Param("points", "points", "linha: [[x0, y0], [x1, y1]]"),
        Param("line_width", "number", "largura da linha (px)", default=4.0, minimum=0.01),
        Param("color", "color", "cor (padrão: a da frente)"),
        Param("opacity", "number", "opacidade do preenchimento, 0..1", default=1.0, minimum=0, maximum=1),
        Param("path", "object", "kind=path: {rule: nonzero|evenodd, subpaths: [{closed, points: [[x, y] ou "
              "[x, y, in_x, in_y, out_x, out_y], ...]}]}"),
        Param("name", "string", "nome da camada")), group=group)

    def read_path(session, v):
        index = active_index(session, v)
        values = session.engine.layer_path(index)
        if values is None:
            raise CommandError("layer.path: a camada não é uma camada de forma")
        return {"index": index, "path": path_spec(values)}

    def write_path(session, v):
        index = active_index(session, v)
        if session.engine.layer_path(index) is None:
            raise CommandError("layer.set_path: a camada não é uma camada de forma")
        if not session.engine.set_layer_path(index, path_values(v["path"])):
            raise CommandError("layer.set_path: caminho inválido, igual ao atual ou camada bloqueada")
        return {"index": index}

    yield Command("layer.path", "Caminho da camada de forma (âncoras e alças, coordenadas do documento)", read_path, (
        Param("index", "int", "camada (padrão: a ativa)", minimum=0),), group=group)
    yield Command("layer.set_path", "Troca o caminho da camada de forma (um estado)", write_path, (
        Param("index", "int", "camada (padrão: a ativa)", minimum=0),
        Param("path", "object", "{rule, subpaths: [{closed, points}]} como em layer.path", True)), group=group)

    yield Command("layer.liquify", "Liquefazer a camada ativa com um traço do pincel", liquify, (
        Param("tool", "enum", "push empurra, reconstruct volta ao original, twirl_cw/twirl_ccw giram, "
              "pucker contrai, bloat infla", default="push", choices=LIQUIFY_TOOLS),
        Param("points", "points", "traço [[x, y], ...] em pixels do documento; um ponto só aplica no lugar", True),
        Param("size", "number", "diâmetro do pincel (px)", default=100.0, minimum=2, maximum=LIQUIFY_MAX_SIZE),
        Param("pressure", "number", "pressão (%)", default=50.0, minimum=0, maximum=100),
        Param("density", "number", "densidade: 0 queda suave desde o centro, 100 quase uniforme (%)",
              default=50.0, minimum=0, maximum=100),
        Param("repeat", "int", "repetir o traço (útil para girar, contrair e inflar no lugar)", default=1,
              minimum=1, maximum=100)), group=group)
