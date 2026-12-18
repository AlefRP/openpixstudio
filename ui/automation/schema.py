"""Descrição e conferência dos parâmetros de um comando de automação.

Tudo o que chega da linha de comando, de um script JSON ou de um agente de IA passa
por aqui antes de tocar no motor: chave desconhecida, tipo errado, número não finito
ou fora da faixa viram CommandError com o nome do parâmetro, e nada é executado.
"""

from dataclasses import dataclass, field
import json
import math
import re

HEX_COLOR = re.compile(r"^#?([0-9a-fA-F]{6})$")
MAX_POINTS = 100_000
MAX_TEXT = 10_000


class CommandError(Exception):
    """Pedido recusado: parâmetro inválido, comando indisponível ou o motor recusou."""


@dataclass(frozen=True)
class Param:
    name: str
    type: str  # int, number, bool, string, path, color, enum, points, point, object
    description: str = ""
    required: bool = False
    default: object = None
    minimum: float | None = None
    maximum: float | None = None
    choices: tuple = ()
    # Valores também aceitos, mas fora de `choices`: são os nomes antigos, de antes
    # dos ids estáveis, mantidos para não quebrar script nem ação já gravada.
    aliases: tuple = ()

    def describe(self):
        out = {"name": self.name, "type": self.type, "required": self.required, "description": self.description}
        if self.default is not None:
            out["default"] = self.default
        if self.minimum is not None:
            out["minimum"] = self.minimum
        if self.maximum is not None:
            out["maximum"] = self.maximum
        if self.choices:
            out["choices"] = list(self.choices)
        return out

    def json_schema(self):
        kinds = {
            "int": {"type": "integer"}, "number": {"type": "number"}, "bool": {"type": "boolean"},
            "string": {"type": "string"}, "path": {"type": "string"}, "object": {"type": "object"},
            "color": {"type": ["string", "array"], "description": "#rrggbb ou [r, g, b] de 0 a 255"},
            "enum": {"type": "string", "enum": list(self.choices)},
            "point": {"type": "array", "items": {"type": "number"}, "minItems": 2, "maxItems": 2},
            "points": {"type": "array", "items": {"type": "array", "items": {"type": "number"},
                                                   "minItems": 2, "maxItems": 2}},
            "ints": {"type": "array", "items": {"type": "integer"}, "minItems": 1},
        }
        schema = dict(kinds.get(self.type, {}))
        if self.description:
            schema["description"] = self.description + (f" ({schema['description']})" if "description" in schema else "")
        if self.minimum is not None:
            schema["minimum"] = self.minimum
        if self.maximum is not None:
            schema["maximum"] = self.maximum
        if self.default is not None:
            schema["default"] = self.default
        return schema


@dataclass
class Command:
    id: str
    label: str
    run: object  # (session, params) -> dict | None
    params: tuple = ()
    group: str = ""
    needs_document: bool = True
    native: int | None = None  # CMD do motor: o estado diz se está habilitado
    enabled: object = None  # (state) -> bool, para regras além de "há documento"
    description: str = ""
    writes_files: bool = False
    extra: dict = field(default_factory=dict)

    def describe(self, state):
        enabled, reason = self.availability(state)
        return {
            "id": self.id, "label": self.label, "group": self.group, "description": self.description,
            "params": [p.describe() for p in self.params], "enabled": enabled,
            "disabled_reason": reason, "needs_document": self.needs_document and not state.get("doc"),
        }

    def availability(self, state):
        if self.needs_document and not state.get("doc"):
            return False, "nenhum documento aberto"
        if self.native is not None:
            for command in state["commands"]:
                if command["id"] == self.native and not command["enabled"]:
                    return False, "indisponível no estado atual (ex.: sem seleção, camada bloqueada ou sem histórico)"
        if self.enabled is not None and not self.enabled(state):
            return False, "indisponível no estado atual"
        return True, None

    def input_schema(self):
        return {
            "type": "object",
            "properties": {p.name: p.json_schema() for p in self.params},
            "required": [p.name for p in self.params if p.required],
            "additionalProperties": False,
        }


def _finite(value, name):
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        raise CommandError(f"`{name}` precisa ser um número finito")
    return value


def _range(param, value):
    if param.minimum is not None and value < param.minimum:
        raise CommandError(f"`{param.name}` = {value} abaixo do mínimo {param.minimum}")
    if param.maximum is not None and value > param.maximum:
        raise CommandError(f"`{param.name}` = {value} acima do máximo {param.maximum}")
    return value


def parse_color(value, name="color"):
    """'#rrggbb', 'rrggbb' ou [r, g, b] (0..255) -> (r, g, b)."""
    if isinstance(value, str):
        match = HEX_COLOR.match(value.strip())
        if not match:
            raise CommandError(f"`{name}` precisa ser #rrggbb")
        number = int(match.group(1), 16)
        return number >> 16 & 255, number >> 8 & 255, number & 255
    if isinstance(value, (list, tuple)) and len(value) in (3, 4):
        channels = []
        for channel in value[:3]:
            if isinstance(channel, bool) or not isinstance(channel, int) or not 0 <= channel <= 255:
                raise CommandError(f"`{name}` precisa de inteiros de 0 a 255")
            channels.append(channel)
        return tuple(channels)
    raise CommandError(f"`{name}` precisa ser #rrggbb ou [r, g, b]")


def _point(value, name):
    if not isinstance(value, (list, tuple)) or len(value) < 2:
        raise CommandError(f"`{name}` precisa de pontos [x, y]")
    return float(_finite(value[0], name)), float(_finite(value[1], name))


def _check(param, value):
    kind = param.type
    if kind == "int":
        if isinstance(value, float) and value.is_integer():
            value = int(value)
        if isinstance(value, bool) or not isinstance(value, int):
            raise CommandError(f"`{param.name}` precisa ser inteiro")
        return _range(param, value)
    if kind == "number":
        return _range(param, float(_finite(value, param.name)))
    if kind == "bool":
        if not isinstance(value, bool):
            raise CommandError(f"`{param.name}` precisa ser true ou false")
        return value
    if kind in ("string", "path"):
        if not isinstance(value, str) or (kind == "path" and not value.strip()):
            raise CommandError(f"`{param.name}` precisa ser texto")
        if len(value) > MAX_TEXT:
            raise CommandError(f"`{param.name}` longo demais")
        return value
    if kind == "color":
        return parse_color(value, param.name)
    if kind == "enum":
        if value not in param.choices and value not in param.aliases:
            raise CommandError(f"`{param.name}` = {value!r}; use um de: {', '.join(map(str, param.choices))}")
        return value
    if kind == "point":
        return _point(value, param.name)
    if kind == "points":
        if not isinstance(value, (list, tuple)) or not value:
            raise CommandError(f"`{param.name}` precisa de uma lista de pontos [[x, y], ...]")
        if len(value) > MAX_POINTS:
            raise CommandError(f"`{param.name}` tem pontos demais (máximo {MAX_POINTS})")
        return [_point(point, param.name) for point in value]
    if kind == "ints":
        if (not isinstance(value, (list, tuple)) or not value or len(value) > MAX_POINTS
                or not all(isinstance(item, int) and not isinstance(item, bool) for item in value)):
            raise CommandError(f"`{param.name}` precisa ser uma lista de inteiros (1 a {MAX_POINTS})")
        return [_range(param, item) for item in value]
    if kind == "list":
        if not isinstance(value, (list, tuple)) or not all(isinstance(item, str) for item in value):
            raise CommandError(f"`{param.name}` precisa ser uma lista de textos")
        return list(value)
    if kind == "object":
        if not isinstance(value, dict):
            raise CommandError(f"`{param.name}` precisa ser um objeto")
        return value
    raise CommandError(f"tipo de parâmetro desconhecido: {kind}")


def validate(command, params):
    """Parâmetros conferidos e com os padrões; recusa chaves que o comando não conhece."""
    if params is None:
        params = {}
    if not isinstance(params, dict):
        raise CommandError(f"os parâmetros de `{command.id}` precisam ser um objeto JSON")
    known = {p.name: p for p in command.params}
    for key in params:
        if key not in known:
            expected = ", ".join(known) or "nenhum"
            raise CommandError(f"parâmetro desconhecido `{key}` em `{command.id}` (esperados: {expected})")
    out = {}
    for name, param in known.items():
        if name in params and params[name] is not None:
            out[name] = _check(param, params[name])
        elif param.required:
            raise CommandError(f"`{command.id}` precisa do parâmetro `{name}`")
        elif param.default is not None:
            out[name] = param.default
    return out


def parse_cli_value(text):
    """Valor de `chave=valor` na linha de comando: JSON quando der (números, true, listas), senão texto."""
    try:
        return json.loads(text)
    except ValueError:
        return text
