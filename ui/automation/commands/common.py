"""Valores fixos da automação e atalhos das famílias de comandos.

A sessão (ui/automation/session.py) e as famílias (ui/automation/commands/) leem daqui
os mesmos nomes e códigos, para que um pedido feito por texto tenha sempre o mesmo
significado em qualquer comando:
- ids de ferramenta, teclas, modificadores, botões do mouse e códigos de ponteiro;
- modos de seleção e tipos de camada, como aparecem em doc.inspect;
- extensões aceitas ao abrir, salvar e exportar; limite de pontos das curvas.

Os números acompanham os enums do motor (ui/native.py e src/editor/tools/tool.h).
`native_command()` monta o comando que só repassa um CMD ao motor.
"""

from ui.automation.schema import Command
from ui.native import CMD, TOOLS


TOOL_IDS = (
    "move", "marquee_rect", "marquee_ellipse", "lasso", "magic_wand", "crop", "eyedropper",
    "brush", "pencil", "eraser", "bucket", "gradient", "hand", "zoom", "clone", "polygon_lasso",
    "shape_rect", "shape_ellipse", "shape_line", "pen",
    "spot_heal", "heal", "patch", "dodge", "burn", "sponge", "blur", "sharpen", "smudge",
    "history_brush", "background_eraser", "magic_eraser", "color_replace", "red_eye", "magnetic_lasso",
    "quick_select", "pattern_stamp", "shape_polygon", "direct_select",
)
assert len(TOOL_IDS) == len(TOOLS), "TOOL_IDS acompanha TOOLS (src/editor/tools/tool.h)"

KEYS = {"escape": 256, "enter": 257, "tab": 258, "backspace": 259, "delete": 260,
        "left": 261, "right": 262, "up": 263, "down": 264}
MODIFIERS = {"shift": 1, "ctrl": 2, "alt": 4}
SELECTION_MODES = ("replace", "add", "subtract", "intersect")
SELECTION_MODIFIERS = {"replace": 0, "add": 1, "subtract": 4, "intersect": 5}
POINTER_PRESS, POINTER_DRAG, POINTER_RELEASE = 0, 1, 2
BUTTONS = {"primary": 0, "secondary": 1, "middle": 2}
LAYER_KINDS = ("raster", "group", "adjustment", "fill")
EXPORT_EXTENSIONS = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".tif", ".tiff", ".psd", ".pcx", ".wbmp", ".pbm",
                     ".pgm", ".ppm", ".pnm", ".pam", ".pfm", ".hdr", ".pic", ".pxr", ".cin", ".dpx"}
PROJECT_EXTENSIONS = {".opx"}
OPEN_EXTENSIONS = EXPORT_EXTENSIONS | PROJECT_EXTENSIONS | {".apx", ".phx", ".gif", ".psb"}
CURVE_CHANNELS = ("rgb", "red", "green", "blue")
CURVE_MAX_POINTS = 16
MAX_SIDE = 20000
VIEWPORT = 2048.0


def hex_color(rgb):
    """`#rrggbb` de uma cor (r, g, b) de 0 a 255."""
    return "#%02x%02x%02x" % tuple(rgb[:3])


def native_command(command_id, name, label, group, *, description="", needs_document=True):
    """Comando que só repassa `command` com o CMD `name`; o estado do motor diz se está habilitado."""
    def run(session, values):
        session.engine.call("command", CMD[name])
    return Command(command_id, label, run, group=group, native=CMD[name], description=description,
                   needs_document=needs_document)
