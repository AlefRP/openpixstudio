"""Comandos de ferramenta: `tool.*` e o corte (`crop.*`).

Escolher a ferramenta, mudar as opções dela no momento, arrastar, clicar e enviar
teclas. Os gestos passam pela sessão (`_gesture`), que usa zoom de 100% e encaixe
desligado para que cada ponto pedido seja o ponto pintado.
"""

from ui.automation.commands.common import BUTTONS, KEYS, TOOL_IDS, native_command
from ui.automation.schema import Command, CommandError, Param


def build(session):
    """Os comandos desta família, na ordem do catálogo."""
    group = "ferramenta"

    def select(session, v):
        session._select_tool(v["tool"])

    def options(session, v):
        known = set(session.state()["settings"]) | {"snap", "snap_guides", "snap_grid", "snap_bounds", "grid_step"}
        for key, value in v["values"].items():
            if key not in known:
                raise CommandError(f"opção desconhecida `{key}`; opções: {', '.join(sorted(known))}")
            if isinstance(value, bool):
                value = float(value)
            if not isinstance(value, (int, float)):
                raise CommandError(f"`{key}` precisa ser número ou true/false")
            session.engine.call("setting", key, float(value))
        return {"settings": session.state()["settings"]}

    def stroke(session, v):
        if "tool" in v:
            session._select_tool(v["tool"])
        session._gesture(v["points"], session._modifiers(v.get("modifiers")), BUTTONS[v["button"]])

    def click(session, v):
        if "tool" in v:
            session._select_tool(v["tool"])
        session._gesture([(v["x"], v["y"])], session._modifiers(v.get("modifiers")), BUTTONS[v["button"]])

    def key(session, v):
        name = v["key"].lower()
        code = KEYS.get(name) or (ord(name.upper()) if len(name) == 1 and name.isalnum() else None)
        if code is None:
            raise CommandError(f"tecla desconhecida `{v['key']}`; use {', '.join(KEYS)} ou uma letra")
        session.engine.call("key", code, session._modifiers(v.get("modifiers")))

    tool = Param("tool", "enum", "ferramenta (padrão: a ativa)", choices=TOOL_IDS)
    modifiers = Param("modifiers", "list", "teclas seguradas: [\"shift\", \"ctrl\", \"alt\"]")
    button = Param("button", "enum", "botão do mouse", default="primary", choices=tuple(BUTTONS))
    yield Command("tool.select", "Escolher ferramenta", select, (
        Param("tool", "enum", "ferramenta", True, choices=TOOL_IDS),), group=group, needs_document=False)
    yield Command("tool.options", "Opções da ferramenta ativa", options, (
        Param("values", "object", "ex.: {\"size\": 30, \"opacity\": 0.5} (frações de 0 a 1 para %)", True),),
        group=group, needs_document=False,
        description="Mesmos nomes de doc.inspect.settings; também snap, snap_guides, snap_grid, snap_bounds, grid_step.")
    yield Command("tool.stroke", "Arrastar com a ferramenta", stroke, (
        Param("points", "points", "caminho [[x, y], ...] em pixels do documento", True), tool, modifiers, button),
        group=group, description="Pincel, lápis, borrachas, carimbos, pincel do histórico, substituição de cor, recuperação, correção, retoque, seleção rápida, olhos vermelhos, degradê, formas, seleções, mover, cortar…")
    yield Command("tool.click", "Clicar com a ferramenta", click, (
        Param("x", "number", "coluna", True), Param("y", "number", "linha", True), tool, modifiers, button),
        group=group, description="Balde, conta-gotas, varinha, borracha mágica, olhos vermelhos, laço poligonal e magnético, caneta, zoom; Alt+clique define a origem do carimbo e do pincel de recuperação.")
    yield Command("tool.key", "Tecla para a ferramenta", key, (
        Param("key", "string", "enter, escape, backspace, delete, setas ou uma letra", True), modifiers),
        group=group, needs_document=False,
        description="Fecha o laço poligonal/magnético ou a caneta (enter), cancela (escape) ou troca de ferramenta pela letra.")
    yield native_command("crop.apply", "CROP_APPLY", "Aplicar corte", group)
    yield native_command("crop.cancel", "CROP_CANCEL", "Cancelar corte", group)
