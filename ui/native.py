"""Fronteira com o motor nativo (openpixstudio_native): assinaturas da ABI e posse dos buffers.

Nenhum processamento de pixels acontece em Python. Regras desta fronteira:

- Toda função `qx_*` recebe o identificador opaco do motor como primeiro argumento.
- Ponteiros devolvidos (pixels, miniaturas, contorno, JSON) pertencem ao motor e
  só valem até a próxima chamada que os reutilize: copie antes de chamar de novo.
- As assinaturas abaixo mudam junto com `src/bridge/*.c`.
"""

import ctypes as C
import json
import math
import os
import shutil
import sys

from ui.paths import NATIVE_LIBRARY, WORK_DIR

# Ordem de CommandId em src/editor/commands.h. Os comandos de efeito vêm depois
# (a partir de `effect_first`, informado pelo motor) e são descritos pelo catálogo.
COMMANDS = (
    "NONE NEW OPEN SAVE SAVE_AS EXPORT CLOSE QUIT UNDO REDO CUT COPY PASTE FILL_FG FILL_BG CLEAR "
    "IMAGE_SIZE CANVAS_SIZE ROTATE_CW ROTATE_CCW ROTATE_180 FLIP_H FLIP_V CROP_SELECTION CROP_APPLY CROP_CANCEL "
    "LAYER_NEW LAYER_DUPLICATE LAYER_DELETE LAYER_RAISE LAYER_LOWER LAYER_MERGE_DOWN FLATTEN LAYER_FLIP_H LAYER_FLIP_V "
    "SELECT_ALL DESELECT SELECT_INVERT ZOOM_IN ZOOM_OUT ZOOM_FIT ZOOM_ACTUAL TOGGLE_PANELS THEME_DARK THEME_LIGHT SHORTCUTS ABOUT"
).split()
CMD = {name: i for i, name in enumerate(COMMANDS)}

# Ordem de ToolId em src/editor/tools/tool.h: (nome, ícone, tecla).
TOOLS = [
    ("Mover", "move", "V"),
    ("Seleção retangular", "square-dashed", "M"),
    ("Seleção elíptica", "circle-dashed", "M"),
    ("Laço", "lasso", "L"),
    ("Varinha mágica", "wand-sparkles", "W"),
    ("Cortar", "crop", "C"),
    ("Conta-gotas", "pipette", "I"),
    ("Pincel", "paintbrush", "B"),
    ("Lápis", "pencil", "B"),
    ("Borracha", "eraser", "E"),
    ("Balde de tinta", "paint-bucket", "G"),
    ("Degradê", "blend", "G"),
    ("Mão", "hand", "H"),
    ("Zoom", "zoom-in", "Z"),
    ("Carimbo", "stamp", "S"),
    ("Laço poligonal", "lasso-polygon", "L"),
    ("Retângulo", "square", "U"),
    ("Elipse", "circle", "U"),
    ("Linha", "slash", "U"),
    ("Caneta", "pen-tool", "P"),
    # leva 3 (especificacao/18)
    ("Recuperação para manchas", "bandage", "J"),
    ("Pincel de recuperação", "heal-brush", "J"),
    ("Correção", "patch", "J"),
    ("Superexposição", "dodge", "O"),
    ("Subexposição", "burn", "O"),
    ("Esponja", "sponge", "O"),
    ("Desfoque", "droplet", "R"),
    ("Nitidez", "sharpen", "R"),
    ("Borrar", "smudge", "R"),
    # leva 3b (especificacao/19)
    ("Pincel do histórico", "history-brush", "Y"),
    ("Borracha de fundo", "eraser-background", "E"),
    ("Borracha mágica", "eraser-magic", "E"),
    ("Substituição de cor", "color-replace", "B"),
    ("Olhos vermelhos", "red-eye", "J"),
    ("Laço magnético", "lasso-magnetic", "L"),
    ("Seleção rápida", "quick-select", "W"),
    ("Carimbo de padrão", "pattern-stamp", "S"),
    # especificacao/26
    ("Polígono", "shape-polygon", "U"),
    ("Seleção direta", "direct-select", "A"),
]
(TOOL_MOVE, TOOL_MARQUEE_RECT, TOOL_MARQUEE_ELLIPSE, TOOL_LASSO, TOOL_MAGIC_WAND, TOOL_CROP,
 TOOL_EYEDROPPER) = range(7)
TOOL_BRUSH, TOOL_PENCIL, TOOL_ERASER, TOOL_BUCKET, TOOL_GRADIENT, TOOL_HAND, TOOL_ZOOM = range(7, 14)
TOOL_CLONE = 14
TOOL_POLYGON_LASSO = 15
TOOL_SHAPE_RECT, TOOL_SHAPE_ELLIPSE, TOOL_SHAPE_LINE, TOOL_PEN = range(16, 20)
TOOL_SPOT_HEAL, TOOL_HEAL, TOOL_PATCH = range(20, 23)
TOOL_DODGE, TOOL_BURN, TOOL_SPONGE, TOOL_BLUR, TOOL_SHARPEN, TOOL_SMUDGE = range(23, 29)
(TOOL_HISTORY_BRUSH, TOOL_BG_ERASER, TOOL_MAGIC_ERASER, TOOL_COLOR_REPLACE, TOOL_RED_EYE, TOOL_MAGNETIC_LASSO,
 TOOL_QUICK_SELECT, TOOL_PATTERN_STAMP) = range(29, 37)
TOOL_SHAPE_POLYGON = 37
TOOL_DIRECT_SELECT = 38
# Formas de qx_shape_add (EdShapeKind, src/editor/edit_shape.h) e quantos parâmetros cada uma leva.
SHAPE_KINDS = ("rect", "ellipse", "polygon", "line", "path")
SHAPE_PARAMS = {"rect": 5, "ellipse": 4, "polygon": 6, "line": 5}
PATH_MAX_VALUES = 2 + 2 * 4096 + 6 * 65536  # PX_PATH_MAX_VALUES
# Eixos da simetria (PX_SYMMETRY_*), combináveis; a opção "symmetry" vai de 0 a 3.
SYMMETRY_VERTICAL, SYMMETRY_HORIZONTAL = 1, 2
# Faixa de tons da superexposição/subexposição (PxToneRange).
TONE_RANGES = ("Sombras", "Meios-tons", "Realces")

# Códigos de qx_selection_modify e qx_layer_mask (ver src/bridge/bridge_layers.c).
SELECTION_FEATHER, SELECTION_EXPAND, SELECTION_CONTRACT, SELECTION_BORDER, SELECTION_SMOOTH = range(5)
# Códigos de src/bridge/bridge_edit.c.
SELECT_RESELECT, SELECT_GROW, SELECT_SIMILAR = range(3)
RANGE_SAMPLED, RANGE_HIGHLIGHTS, RANGE_MIDTONES, RANGE_SHADOWS = range(4)
STROKE_INSIDE, STROKE_CENTER, STROKE_OUTSIDE = range(3)
ALIGN_LEFT, ALIGN_HCENTER, ALIGN_RIGHT, ALIGN_TOP, ALIGN_VCENTER, ALIGN_BOTTOM = range(6)
TRIM_TRANSPARENT, TRIM_TOP_LEFT, TRIM_BOTTOM_RIGHT = range(3)
TRIM_ALL = 15
MASK_ADD, MASK_REMOVE, MASK_APPLY, MASK_INVERT, MASK_ENABLE, MASK_FILL, MASK_TO_SELECTION = range(7)
MASK_REVEAL_ALL, MASK_HIDE_ALL, MASK_FROM_SELECTION = range(3)

# Valores de EdDialog (src/editor/host.h) que o motor devolve em qx_dialog.
DIALOG_EFFECT = 4
DIALOG_MESSAGE = 9

# Leva 2 (src/bridge/bridge_document.c e especificacao/17).
KIND_RASTER, KIND_GROUP, KIND_ADJUSTMENT, KIND_FILL = range(4)
GUIDE_ADD, GUIDE_MOVE, GUIDE_REMOVE, GUIDE_CLEAR = range(4)
CHANNEL_SAVE, CHANNEL_LOAD, CHANNEL_DELETE, CHANNEL_RENAME = range(4)
# qx_layer: 0 escolher só esta, 1 visível, 2 bloqueio, 3 opacidade, 4 modo, 5 nome,
# 6 Ctrl+clique (entra/sai da escolha), 7 Shift+clique (faixa a partir da ativa)
LAYER_SELECT, LAYER_VISIBLE, LAYER_LOCKED, LAYER_OPACITY, LAYER_BLEND, LAYER_RENAME = range(6)
LAYER_PICK_TOGGLE, LAYER_PICK_RANGE = 6, 7
# qx_layers: operações sobre as camadas escolhidas
LAYERS_LINK, LAYERS_UNLINK, LAYERS_ALIGN, LAYERS_DISTRIBUTE, LAYERS_DELETE = range(5)
# alinhamento (qx_layer_align e qx_layers): bordas e centros
ALIGN_LEFT, ALIGN_HCENTER, ALIGN_RIGHT, ALIGN_TOP, ALIGN_VCENTER, ALIGN_BOTTOM = range(6)
SEL_REPLACE, SEL_ADD, SEL_SUBTRACT, SEL_INTERSECT = range(4)
TARGET_PIXELS, TARGET_MASK = range(2)
FILL_SOLID, FILL_GRADIENT, FILL_PATTERN = range(3)
# Rótulos para a tela (ui/translations.py os traduz) e, na mesma ordem, os ids
# estáveis que a linha de comando aceita: o id não muda com o idioma.
GRADIENT_KINDS = ("Linear", "Radial", "Angular", "Refletido", "Losango")
GRADIENT_IDS = ("linear", "radial", "angular", "reflected", "diamond")
GRADIENT_MAX_STOPS = 16  # PX_GRADIENT_MAX_STOPS (src/core/px_fill.h)
# kind, gradient, reverse, color[4], color2[4], angle, scale, padrão, nº de paradas, 16 × (posição, RGBA)
FILL_STOP_FIRST = 15
FILL_VALUES = FILL_STOP_FIRST + GRADIENT_MAX_STOPS * 5
# Estilos de camada (especificacao/23): ordem de PxStyleKind e dos 20 valores de cada efeito
STYLE_KINDS = ("drop_shadow", "inner_shadow", "outer_glow", "inner_glow", "bevel", "satin",
               "color_overlay", "gradient_overlay", "stroke")
STYLE_FIELDS = ("enabled", "blend", "opacity", "color", "color2", "angle", "distance", "spread", "size",
                "variant", "depth", "altitude", "opacity2", "blend2", "invert", "soften")
STYLE_HEAD_VALUES = 9
STYLE_FX_VALUES = 20
STYLE_VALUES = STYLE_HEAD_VALUES + len(STYLE_KINDS) * STYLE_FX_VALUES
REFINE_OUTPUTS = ("Seleção", "Máscara de camada", "Nova camada com máscara")  # EditRefineOutput
REFINE_VIEWS = ("Contorno", "Sobreposição", "Sobre preto", "Sobre branco")  # EditRefineView
LIQUIFY_TOOLS = ("push", "reconstruct", "twirl_cw", "twirl_ccw", "pucker", "bloat")  # PxLiquifyTool
LIQUIFY_MAX_SIZE = 1500

# PxImageFormat (src/io/px_image.h): (nome, extensões) na ordem do diálogo Exportar.
EXPORT_FORMATS = (
    ("PNG", ("png",)),
    ("JPG", ("jpg", "jpeg")),
    ("TIFF", ("tif", "tiff")),
    ("BMP", ("bmp",)),
    ("TGA", ("tga",)),
    ("PSD", ("psd",)),
    ("PCX", ("pcx",)),
    ("WBMP", ("wbmp",)),
    ("PNM", ("ppm", "pnm", "pbm", "pgm", "pam", "pfm")),
    ("HDR", ("hdr", "pic")),
    ("PXR", ("pxr",)),
    ("CIN", ("cin",)),
    ("DPX", ("dpx",)),
)
FORMAT_PNG, FORMAT_JPEG, FORMAT_TIFF, FORMAT_BMP, FORMAT_TGA, FORMAT_PSD = range(6)
FORMAT_PCX, FORMAT_WBMP, FORMAT_PNM = range(6, 9)
FORMAT_HDR, FORMAT_PIXAR, FORMAT_CINEON, FORMAT_DPX = range(9, 13)
DEPTH16_FORMATS = (FORMAT_PNG, FORMAT_TIFF, FORMAT_PSD)  # gravam 16 bits por canal (px_export_depth_allowed)
RESAMPLE_NEAREST, RESAMPLE_BILINEAR, RESAMPLE_BICUBIC = range(3)  # PxResample
MAX_DIMENSION = 20000  # PX_MAX_DIM

ABI_VERSION = 12  # QX_ABI_VERSION em src/bridge/bridge_internal.h
THUMB_SIZE = 48  # QX_THUMB_SIZE

_SIGNATURES = {
    "create": (C.c_void_p, []),
    "destroy": (None, []),
    "state": (C.c_char_p, []),
    "catalog": (C.c_char_p, []),
    "open": (C.c_int, [C.c_char_p]),
    "new": (None, [C.c_int] * 3),
    # largura, altura, fundo RGBA 0..255, ppi, nome (vazio = "Sem título-N"); 1 se criou
    "new_document": (C.c_int, [C.c_int] * 6 + [C.c_float, C.c_char_p]),
    "save": (C.c_int, [C.c_char_p, C.c_int]),
    # caminho, formato (EXPORT_FORMATS), qualidade 1..100, largura, altura (0 = documento),
    # reamostragem (RESAMPLE_*), transparência, bits por canal (8; 16 em DEPTH16_FORMATS); 1 se gravou
    "export": (C.c_int, [C.c_char_p] + [C.c_int] * 7),
    "export_estimate": (C.c_double, [C.c_int] * 7),  # bytes aproximados; -1 em erro
    "activate": (None, [C.c_int]),
    "close": (C.c_int, [C.c_int, C.c_int]),
    "command": (None, [C.c_int]),
    "dialog": (C.c_int, []),
    "modal": (None, [C.c_int]),
    "viewport": (None, [C.c_float] * 2),
    "tool": (None, [C.c_int]),
    "pointer": (None, [C.c_int, C.c_float, C.c_float, C.c_int, C.c_int]),
    # como "pointer", com a pressão da caneta 0..1 no fim (fora da faixa conta como 1)
    "pointer_pressure": (None, [C.c_int, C.c_float, C.c_float, C.c_int, C.c_int, C.c_float]),
    "scroll": (None, [C.c_float] * 3),
    "key": (None, [C.c_int] * 2),
    "space": (None, [C.c_int]),
    "color": (None, [C.c_int] * 4),
    "setting": (None, [C.c_char_p, C.c_float]),
    "layer": (None, [C.c_int, C.c_int, C.c_float, C.c_char_p]),
    "history": (None, [C.c_int]),
    "resize": (None, [C.c_int] * 3),
    "transform": (C.c_int, [C.c_double, C.c_double, C.c_double, C.c_int, C.c_int]),
    "transform_preview": (C.c_void_p, [C.c_double, C.c_double, C.c_double, C.c_int, C.c_int]),
    "effect_set": (None, [C.c_char_p, C.c_float]),
    "effect_curve": (None, [C.c_int, C.POINTER(C.c_float), C.c_int]),
    "effect_curve_lut": (C.POINTER(C.c_ubyte), [C.c_int]),
    "effect_end": (None, [C.c_int]),
    "effect_preview": (None, [C.c_int]),  # caixa Visualizar do diálogo de efeito
    "effect_step": (C.c_int, [C.c_int]),  # prévia em fatias de até N ms; 1 = ainda faltam blocos
    "pixels": (C.c_void_p, []),
    # a mesma imagem + área mudada desde o quadro *frame (o canvas copia só ela)
    "pixels_since": (C.c_void_p, [C.POINTER(C.c_uint), C.POINTER(C.c_int)]),
    "transform_preview_area": (C.c_int, [C.POINTER(C.c_int)]),  # área refeita no último quadro
    "thumb": (C.c_void_p, [C.c_int]),
    "mask_thumb": (C.c_void_p, [C.c_int]),
    "outline": (C.POINTER(C.c_float), [C.POINTER(C.c_int)]),
    "selection_modify": (C.c_int, [C.c_int, C.c_float]),
    "layer_mask": (C.c_int, [C.c_int, C.c_int]),
    "layer_merge_visible": (C.c_int, []),
    "layer_rasterize": (C.c_int, []),
    "layer_source": (C.c_char_p, [C.c_int]),
    "group": (C.c_int, [C.c_int, C.c_int]),
    "adjustment_begin": (C.c_int, [C.c_int, C.c_int]),
    "text_layer_put": (
        C.c_int,
        [C.c_int, C.c_char_p, C.c_int, C.c_int, C.c_int, C.c_int, C.c_char_p, C.c_char_p],
    ),
    "histogram": (C.c_int, [C.c_int, C.POINTER(C.c_uint32), C.POINTER(C.c_uint32)]),
    "selection_command": (C.c_int, [C.c_int]),
    "select_color_range": (C.c_int, [C.c_int] * 6),
    "color_range_preview": (C.c_void_p, [C.c_int] * 6 + [C.POINTER(C.c_int)] * 2),
    "fill": (C.c_int, [C.c_int] * 3 + [C.c_float, C.c_int, C.c_int]),
    "stroke": (C.c_int, [C.c_int] * 3 + [C.c_float, C.c_int, C.c_float, C.c_int, C.c_int]),
    "layer_align": (C.c_int, [C.c_int]),
    # várias camadas (especificacao/21): op LAYERS_*, how = alinhamento 0..5; 1 se mudou
    "layers": (C.c_int, [C.c_int, C.c_int]),
    # Navegador: zoom (<= 0 mantém) e o ponto da imagem que vai ao centro da área
    "view": (None, [C.c_float] * 3),
    "trim": (C.c_int, [C.c_int, C.c_int]),
    "reveal_all": (C.c_int, []),
    "copy_merged": (None, []),
    "clipboard_set": (C.c_int, [C.c_char_p, C.c_size_t, C.c_size_t, C.c_int, C.c_int]),
    "clipboard": (C.c_void_p, [C.POINTER(C.c_int)] * 2),
    "layer_clip": (C.c_int, [C.c_int, C.c_int]),
    "fill_layer": (C.c_int, [C.c_int, C.POINTER(C.c_float)]),
    "fill_default": (None, [C.c_int, C.POINTER(C.c_float)]),
    "style_value_count": (C.c_int, []),
    "layer_style_get": (C.c_int, [C.c_int, C.POINTER(C.c_float)]),
    "layer_style_set": (C.c_int, [C.c_int, C.POINTER(C.c_float)]),
    "layer_style_preview": (C.c_int, [C.c_int, C.POINTER(C.c_float)]),
    "layer_style_end": (C.c_int, [C.c_int]),
    "layer_style_bake": (C.c_int, [C.c_int]),
    "content_fill": (C.c_int, []),
    "content_scale": (C.c_int, [C.c_int, C.c_int, C.c_int]),
    "layer_content_bounds": (C.c_int, [C.c_int, C.POINTER(C.c_int)]),
    "refine_preview": (C.c_int, [C.POINTER(C.c_float), C.c_int, C.c_int]),
    "refine_end": (C.c_int, [C.c_int, C.c_int]),
    "selection_refine": (C.c_int, [C.POINTER(C.c_float), C.c_int, C.c_int]),
    "liquify_begin": (C.c_int, [C.POINTER(C.c_int)]),
    "liquify_stroke": (C.c_int, [C.c_int, C.POINTER(C.c_float), C.c_float, C.c_float, C.c_float, C.c_float,
                                 C.POINTER(C.c_int)]),
    "liquify_reset": (C.c_int, []),
    "liquify_read": (C.c_int, [C.c_int, C.c_int, C.c_int, C.c_int, C.c_char_p, C.c_size_t]),
    "liquify_end": (C.c_int, [C.c_int]),
    # camadas de forma (especificacao/26)
    "shape_add": (C.c_int, [C.c_int, C.POINTER(C.c_float), C.c_int, C.POINTER(C.c_float), C.c_char_p]),
    "layer_path": (C.c_int, [C.c_int, C.POINTER(C.c_float), C.c_int]),
    "layer_set_path": (C.c_int, [C.c_int, C.POINTER(C.c_float), C.c_int]),
    "shape_transform": (C.c_int, [C.POINTER(C.c_double)]),
    "shape_transform_preview": (C.c_void_p, [C.POINTER(C.c_double)]),
    "composite_without": (C.c_void_p, [C.c_int]),
    # Consulta de cores (especificacao/29): .cube carregado no motor, prévia e aplicação 0..1
    "lut_load": (C.c_int, [C.c_char_p]),
    "lut_clear": (None, []),
    "lut_preview": (C.c_void_p, [C.c_float]),
    "lut_apply": (C.c_int, [C.c_float]),
    "guide": (C.c_int, [C.c_int, C.c_int, C.c_int, C.c_float]),
    "channel": (C.c_int, [C.c_int, C.c_int, C.c_int, C.c_int, C.c_char_p]),
    "quick_mask": (C.c_int, [C.c_int]),
    "paint_target": (C.c_int, [C.c_int]),
    "transform_quad": (C.c_int, [C.POINTER(C.c_double)]),
    "transform_quad_preview": (C.c_void_p, [C.POINTER(C.c_double)]),
    "selection_transform": (C.c_int, [C.POINTER(C.c_double)]),
    # leva 3b (src/bridge/bridge_library.c): pontas numeradas a partir de 1, padrões a partir de 0
    "history_source": (C.c_int, [C.c_int]),
    "define_tip": (C.c_int, []),
    "tip_load": (C.c_int, [C.c_char_p]),
    "tip_save": (C.c_int, [C.c_int, C.c_char_p]),
    "tip_remove": (C.c_int, [C.c_int]),
    "tip_preview": (C.c_int, [C.c_int, C.c_int, C.c_void_p, C.c_size_t]),
    "define_pattern": (C.c_int, [C.c_char_p]),
    "pattern_load": (C.c_int, [C.c_char_p, C.c_char_p]),
    "pattern_save": (C.c_int, [C.c_int, C.c_char_p]),
    "pattern_remove": (C.c_int, [C.c_int]),
    "pattern_preview": (C.c_int, [C.c_int, C.c_int, C.c_void_p, C.c_size_t]),
    # degradê com paradas e preenchimento com padrão (especificacao/19)
    "gradient_stops": (C.c_int, [C.c_int, C.POINTER(C.c_float)]),
    "fill_pattern": (C.c_int, [C.c_int, C.c_float, C.c_int, C.c_int]),
    # cópias para recuperação (src/editor/editor_files.c)
    "save_recovery": (C.c_int, [C.c_int, C.c_char_p]),
    "open_recovery": (C.c_int, [C.c_char_p, C.c_char_p, C.c_char_p]),
    # amostras de cor .aco/.ase (src/io/px_swatch.h)
    "swatches_read": (C.c_int, [C.c_char_p, C.c_void_p, C.c_void_p, C.c_int, C.c_int]),
    "swatches_write": (C.c_int, [C.c_char_p, C.c_int, C.c_int, C.c_void_p, C.c_char_p]),
    "place": (C.c_int, [C.c_char_p, C.c_int, C.c_int, C.c_int]),
    # objeto inteligente (especificacao/32)
    "layer_to_smart": (C.c_int, []),
    "smart_replace": (C.c_int, [C.c_char_p]),
    "smart_export": (C.c_int, [C.c_char_p]),
    "insert_rgba": (C.c_int, [C.c_char_p, C.c_size_t, C.c_size_t, C.c_int, C.c_int, C.c_int, C.c_int, C.c_char_p]),
    "selection_mask": (C.c_void_p, [C.POINTER(C.c_int)] * 2),
    "selection_set": (C.c_int, [C.c_char_p, C.c_size_t, C.c_int, C.c_int, C.c_int]),
}
PREVIEW_MAX = 512  # lado máximo das prévias de pontas e padrões
SWATCH_MAX = 4096  # PX_SWATCH_MAX
SWATCH_NAME = 64  # PX_SWATCH_NAME: bytes UTF-8 com o zero final
SWATCH_FORMATS = (".aco", ".ase")  # PxSwatchFormat


def _private_library_copy():
    """Caminho da biblioteca a carregar.

    No desenvolvimento, cada processo carrega uma cópia própria: no Windows uma DLL
    carregada não pode ser sobrescrita, e sem a cópia qualquer janela aberta (ou um
    teste parado) impediria recompilar o motor. Cópias de processos que já
    terminaram são apagadas aqui; as que ainda estão em uso ficam para depois.
    O aplicativo empacotado usa a biblioteca dele diretamente.
    """
    if getattr(sys, "frozen", False):
        return NATIVE_LIBRARY
    runtime = WORK_DIR / "runtime"
    runtime.mkdir(parents=True, exist_ok=True)
    for old in runtime.glob("openpixstudio_native-*" + NATIVE_LIBRARY.suffix):
        try:
            old.unlink()
        except OSError:
            pass  # ainda carregada por outro processo
    copy = runtime / f"openpixstudio_native-{os.getpid()}{NATIVE_LIBRARY.suffix}"
    shutil.copy2(NATIVE_LIBRARY, copy)
    return copy


def _style_from_values(values):
    """Estilo em dicionário: preenchimento, Mesclar se e um dicionário por efeito."""
    effects = {}
    for k, kind in enumerate(STYLE_KINDS):
        v = values[STYLE_HEAD_VALUES + k * STYLE_FX_VALUES:STYLE_HEAD_VALUES + (k + 1) * STYLE_FX_VALUES]
        effects[kind] = {
            "enabled": bool(v[0]), "blend": int(v[1]), "opacity": v[2],
            "color": [int(c) for c in v[3:6]], "color2": [int(c) for c in v[6:9]],
            "angle": v[9], "distance": v[10], "spread": v[11], "size": v[12], "variant": int(v[13]),
            "depth": v[14], "altitude": v[15], "opacity2": v[16], "blend2": int(v[17]),
            "invert": bool(v[18]), "soften": v[19],
        }
    return {"fill_opacity": values[0],
            "blend_if": [[int(x) for x in values[1:5]], [int(x) for x in values[5:9]]],
            "effects": effects}


def _style_values(style):
    """Inverso de _style_from_values; ValueError se faltar algo."""
    values = [float(style["fill_opacity"])]
    for row in style["blend_if"]:
        if len(row) != 4:
            raise ValueError("Mesclar se precisa de quatro valores por faixa.")
        values.extend(float(x) for x in row)
    for kind in STYLE_KINDS:
        fx = style["effects"][kind]
        values += [float(bool(fx["enabled"])), float(fx["blend"]), float(fx["opacity"]),
                   *[float(c) for c in fx["color"]], *[float(c) for c in fx["color2"]],
                   float(fx["angle"]), float(fx["distance"]), float(fx["spread"]), float(fx["size"]),
                   float(fx["variant"]), float(fx["depth"]), float(fx["altitude"]), float(fx["opacity2"]),
                   float(fx["blend2"]), float(bool(fx["invert"])), float(fx["soften"])]
    if len(values) != STYLE_VALUES:
        raise ValueError("Estilo de camada incompleto.")
    return (C.c_float * STYLE_VALUES)(*values)


def _fill_spec(values):
    count = int(values[14])
    stops = [values[FILL_STOP_FIRST + i * 5:FILL_STOP_FIRST + i * 5 + 5] for i in range(count)]
    return {
        "kind": int(values[0]), "gradient": int(values[1]), "reverse": bool(values[2]),
        "color": values[3:7], "color2": values[7:11], "angle": values[11], "scale": values[12],
        "stops": stops, "pattern_index": int(values[13]),
    }


def _stop_values(stops):
    """Paradas [[posição, r, g, b, a], ...] (0..1) como floats; ValueError se o número não couber."""
    stops = [list(map(float, stop)) for stop in (stops or ())]
    if len(stops) == 1 or len(stops) > GRADIENT_MAX_STOPS or any(len(stop) != 5 for stop in stops):
        raise ValueError("Um degradê tem de 2 a 16 paradas de cinco números.")
    return stops


class EngineLoadError(RuntimeError):
    """O motor nativo não carregou: biblioteca ausente, dependência faltando ou ABI de
    outra versão. A mensagem é para pessoas; o detalhe técnico vai em `detail`."""

    def __init__(self, message, detail=""):
        super().__init__(message)
        self.detail = detail


def _load_hint():
    if getattr(sys, "frozen", False):
        return "Reinstale o OpenPix Studio; se continuar, informe o detalhe abaixo."
    command = ("powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1"
               if sys.platform == "win32" else "tools/openpixstudio.sh setup")
    return f"Prepare o ambiente de novo com `{command}` (recompila o motor)."


class Engine:
    """Motor de edição nativo. Um por janela; `close()` libera tudo."""

    _library = None  # um carregamento por processo, compartilhado pelas janelas e testes

    def __init__(self):
        if Engine._library is None:
            try:
                Engine._library = C.CDLL(str(_private_library_copy()))
            except OSError as exc:  # arquivo ausente, DLL de dependência faltando, arquitetura errada
                raise EngineLoadError(
                    f"Não foi possível carregar o motor de edição ({NATIVE_LIBRARY.name}). {_load_hint()}",
                    f"{type(exc).__name__}: {exc}") from exc
        self.dll = Engine._library
        try:
            self.dll.qx_abi_version.restype = C.c_int
        except AttributeError as exc:
            raise EngineLoadError(
                f"{NATIVE_LIBRARY.name} não é o motor do OpenPix Studio. {_load_hint()}", str(exc)) from exc
        found = self.dll.qx_abi_version()
        if found != ABI_VERSION:
            raise EngineLoadError(
                f"O motor de edição é de outra versão (ABI {found}; esta interface espera a "
                f"{ABI_VERSION}). {_load_hint()}",
                f"qx_abi_version() = {found}, ABI_VERSION = {ABI_VERSION}")
        # Só funções com assinatura declarada são chamáveis: sem `argtypes`, o ctypes
        # converteria pelos padrões (float vira double) e corromperia a chamada em silêncio.
        self._functions = {}
        for name, (result, args) in _SIGNATURES.items():
            f = getattr(self.dll, "qx_" + name)
            f.restype = result
            f.argtypes = args if name == "create" else [C.c_void_p] + args
            self._functions[name] = f
        self.handle = self.dll.qx_create()
        if not self.handle:
            raise MemoryError("Não foi possível iniciar o motor de edição.")
        self._catalog = None
        self._settings = None

    def call(self, name, *args):
        function = self._functions.get(name)
        if function is None or name == "create":
            raise AttributeError(f"qx_{name} não tem assinatura em ui/native.py (_SIGNATURES).")
        if not self.handle:  # depois de close(): o C receberia um ponteiro nulo
            raise RuntimeError(f"O motor de edição já foi encerrado (qx_{name}).")
        args = tuple(x.encode("utf-8") if isinstance(x, str) else x for x in args)
        return function(self.handle, *args)

    def state(self):
        return json.loads(self.call("state"))

    def close(self):
        if self.handle:
            self.call("destroy")
            self.handle = None

    # ---- catálogo do motor (não muda durante a execução) ----

    def catalog(self):
        """Descrição de todos os ajustes e filtros: nome, grupo de menu e parâmetros."""
        if self._catalog is None:
            self._catalog = json.loads(self.call("catalog"))["effects"]
        return self._catalog

    def settings(self):
        """Descrição das opções de ferramenta e de preferência: nome, tipo (`kind`), faixa
        (`min`, `max`) e se aparecem no estado (`in_state`)."""
        if self._settings is None:
            self._settings = json.loads(self.call("catalog"))["settings"]
        return self._settings

    def effect(self, kind):
        return self.catalog()[kind]

    # ---- dados copiados para o lado Python ----

    def thumbnail_bytes(self, index, mask=False):
        """RGBA 48 × 48 da camada (ou da máscara dela); None se não houver."""
        pointer = self.call("mask_thumb" if mask else "thumb", index)
        if not pointer:
            return None
        return C.string_at(pointer, THUMB_SIZE * THUMB_SIZE * 4)

    def composite_bytes(self):
        """Cópia RGBA da composição do documento ativo: (bytes, largura, altura) ou None."""
        document = self.state().get("doc")
        pointer = self.call("pixels") if document else None
        if not pointer:
            return None
        width, height = document["w"], document["h"]
        return C.string_at(pointer, width * height * 4), width, height

    def export_estimate(self, options):
        """Bytes aproximados do arquivo com as opções do diálogo Exportar; -1 em erro."""
        o = options
        return self.call("export_estimate", o["format"], o["quality"], o["width"], o["height"],
                         o["resample"], int(o["transparent"]), o.get("depth", 8))

    def export(self, path, options):
        """Exporta com as opções do diálogo Exportar; True se gravou."""
        o = options
        return bool(self.call("export", str(path), o["format"], o["quality"], o["width"], o["height"],
                              o["resample"], int(o["transparent"]), o.get("depth", 8)))

    def layer_source(self, index):
        """Dados de origem de uma camada de texto, ou None.

        O conteúdo vem do arquivo de projeto: se não for um objeto JSON legível, a
        camada é tratada como comum em vez de derrubar o fluxo de edição.
        """
        raw = self.call("layer_source", index)
        if not raw:
            return None
        try:
            source = json.loads(raw)
        except ValueError:  # inclui JSON malformado e UTF-8 inválido
            return None
        return source if isinstance(source, dict) else None

    def tip_preview(self, number, side):
        """Ponta `number` centrada num quadrado side × side, em tons de cinza (255 = tinta); None se não houver."""
        side = max(1, min(int(side), PREVIEW_MAX))
        buffer = C.create_string_buffer(side * side)
        if not self.call("tip_preview", int(number), side, buffer, len(buffer)):
            return None
        return buffer.raw

    def pattern_preview(self, index, side):
        """Padrão `index` num quadrado side × side, RGBA; None se não houver."""
        side = max(1, min(int(side), PREVIEW_MAX))
        buffer = C.create_string_buffer(side * side * 4)
        if not self.call("pattern_preview", int(index), side, buffer, len(buffer)):
            return None
        return buffer.raw

    def read_swatches(self, path):
        """Amostras de um .aco/.ase: [(nome, (r, g, b)), ...]; None se o arquivo for recusado."""
        rgb = C.create_string_buffer(SWATCH_MAX * 3)
        names = C.create_string_buffer(SWATCH_MAX * SWATCH_NAME)
        count = self.call("swatches_read", str(path), rgb, names, SWATCH_MAX, SWATCH_NAME)
        if count < 0:
            return None
        raw = names.raw
        result = []
        for i in range(min(count, SWATCH_MAX)):
            name = raw[i * SWATCH_NAME:(i + 1) * SWATCH_NAME].split(b"\0", 1)[0].decode("utf-8", "replace")
            result.append((name, tuple(rgb.raw[i * 3:i * 3 + 3])))
        return result

    def write_swatches(self, path, swatches):
        """Grava [(nome, (r, g, b)), ...]; o formato vem da extensão (.aco ou .ase)."""
        suffix = str(path).lower()[-4:]
        if suffix not in SWATCH_FORMATS:
            raise ValueError("Use a extensão .aco ou .ase.")
        swatches = list(swatches)[:SWATCH_MAX]
        rgb = bytes(max(0, min(255, int(c))) for _, color in swatches for c in color[:3])
        names = "\n".join(name.replace("\n", " ") for name, _ in swatches)
        return bool(self.call("swatches_write", str(path), SWATCH_FORMATS.index(suffix), len(swatches),
                              rgb or None, names))

    def curve_lut(self, channel):
        """Os 256 valores de saída da curva do canal, como estão no motor."""
        pointer = self.call("effect_curve_lut", channel)
        return bytes(pointer[:256]) if pointer else bytes(range(256))

    def set_curve(self, channel, points):
        flat = [value for point in points for value in point]
        array = (C.c_float * len(flat))(*flat)
        self.call("effect_curve", channel, array, len(points))

    def histogram(self, layer_only=False):
        """(curvas, pico): 4 listas de 256 contagens — luminosidade, R, G, B."""
        bins = (C.c_uint32 * (4 * 256))()
        peak = C.c_uint32()
        if not self.call("histogram", int(layer_only), bins, C.byref(peak)):
            return None, 0
        return [list(bins[c * 256 : (c + 1) * 256]) for c in range(4)], peak.value

    def clipboard_image(self):
        """(bytes RGBA, largura, altura) do conteúdo da área de transferência do motor, ou None."""
        w, h = C.c_int(), C.c_int()
        pointer = self.call("clipboard", C.byref(w), C.byref(h))
        if not pointer or w.value < 1 or h.value < 1:
            return None
        return C.string_at(pointer, w.value * h.value * 4), w.value, h.value

    def set_clipboard_image(self, rgba, width, height, stride=None):
        """Entrega ao motor uma imagem vinda de outro programa; o tamanho é conferido aqui."""
        stride = stride or width * 4
        if width < 1 or height < 1 or stride < width * 4 or len(rgba) < stride * (height - 1) + width * 4:
            raise ValueError("O buffer RGBA não corresponde às dimensões da imagem.")
        return bool(self.call("clipboard_set", bytes(rgba), len(rgba), stride, width, height))

    def insert_image(self, rgba, width, height, x, y, name=""):
        """Camada nova com pixels RGBA8 vindos de fora (ex.: um gerador de imagens)."""
        if width < 1 or height < 1 or len(rgba) < width * height * 4:
            raise ValueError("O buffer RGBA não corresponde às dimensões da imagem.")
        return bool(self.call("insert_rgba", bytes(rgba), len(rgba), width * 4, width, height, x, y, name))

    def place(self, path, x=0, y=0, center=True):
        """Abre a imagem do arquivo e a insere achatada como camada nova."""
        return bool(self.call("place", str(path), int(x), int(y), int(center)))

    def layer_to_smart(self):
        """A camada de pixels ativa vira objeto inteligente (transformações partem do original)."""
        return bool(self.call("layer_to_smart"))

    def smart_replace(self, path):
        """Troca o conteúdo do objeto inteligente ativo pela imagem do arquivo, no mesmo lugar."""
        return bool(self.call("smart_replace", str(path)))

    def smart_export(self, path):
        """Grava o conteúdo original do objeto inteligente ativo (formato pela extensão)."""
        return bool(self.call("smart_export", str(path)))

    def selection_mask(self):
        """(bytes 0..255, largura, altura) da seleção do documento ativo, ou None sem seleção."""
        w, h = C.c_int(), C.c_int()
        pointer = self.call("selection_mask", C.byref(w), C.byref(h))
        if not pointer or w.value < 1 or h.value < 1:
            return None
        return C.string_at(pointer, w.value * h.value), w.value, h.value

    def set_selection_mask(self, data, width, height, mode=0):
        """Seleção a partir de uma máscara do tamanho do documento (mode: 0 substitui,
        1 soma, 2 subtrai, 3 intersecta)."""
        if width < 1 or height < 1 or len(data) < width * height or mode not in range(4):
            raise ValueError("A máscara não corresponde às dimensões informadas.")
        return bool(self.call("selection_set", bytes(data), len(data), width, height, mode))

    def color_range_preview(self, kind, color, fuzziness, invert):
        """(bytes da máscara, largura, altura) do intervalo de cores, sem mudar o documento."""
        w, h = C.c_int(), C.c_int()
        pointer = self.call("color_range_preview", kind, *color, fuzziness, int(invert), C.byref(w), C.byref(h))
        if not pointer:
            return None
        return C.string_at(pointer, w.value * h.value), w.value, h.value

    # ---- leva 2: preenchimento e quatro cantos ----

    def fill_default(self, kind):
        """Especificação inicial de preenchimento (cores da frente e do fundo), no formato do estado."""
        values = (C.c_float * FILL_VALUES)()
        self.call("fill_default", kind, values)
        return _fill_spec(list(values))

    def set_fill_layer(self, index, spec):
        """Cria (index < 0) ou edita uma camada de preenchimento; spec como em state["doc"]["layers"][i]["fill"].

        `stops` (opcional) traz as paradas do degradê; `pattern_index` escolhe o padrão da
        biblioteca (-1 ou ausente mantém o da camada editada)."""
        stops = _stop_values(spec.get("stops"))
        values = [spec["kind"], spec["gradient"], int(bool(spec["reverse"])), *spec["color"], *spec["color2"],
                  spec["angle"], spec["scale"], int(spec.get("pattern_index", -1)), len(stops)]
        if len(values) != FILL_STOP_FIRST:
            raise ValueError("Especificação de preenchimento incompleta.")
        for stop in stops:
            values.extend(stop)
        values.extend([0.0] * (FILL_VALUES - len(values)))
        return bool(self.call("fill_layer", index, (C.c_float * FILL_VALUES)(*values)))

    # ---- estilos de camada (especificacao/23) ----

    def layer_style(self, index):
        """(estilo, tem_estilo) da camada; sem estilo, o dicionário traz os padrões desligados."""
        if self.call("style_value_count") != STYLE_VALUES:
            raise RuntimeError("Estilo de camada: o motor e a interface não concordam no formato.")
        values = (C.c_float * STYLE_VALUES)()
        found = self.call("layer_style_get", index, values)
        if found < 0:
            return None, False
        return _style_from_values(list(values)), bool(found)

    def style_defaults(self):
        """Estilo com os valores iniciais de cada efeito, todos desligados."""
        return self.layer_style(-1)[0]

    def set_layer_style(self, index, style):
        """Grava um estado com o estilo (None limpa)."""
        return bool(self.call("layer_style_set", index, None if style is None else _style_values(style)))

    def preview_layer_style(self, index, style):
        """Mostra o estilo sem histórico; feche com end_layer_style."""
        return bool(self.call("layer_style_preview", index, _style_values(style)))

    def end_layer_style(self, commit):
        return bool(self.call("layer_style_end", int(bool(commit))))

    def bake_layer_style(self, index):
        return bool(self.call("layer_style_bake", index))

    # ---- sensível ao conteúdo (especificacao/24) ----

    def content_fill(self):
        """Refaz a seleção da camada ativa com o entorno; um estado."""
        return bool(self.call("content_fill"))

    def content_scale(self, width, height, protect_selection=False):
        return bool(self.call("content_scale", int(width), int(height), int(bool(protect_selection))))

    def layer_content_bounds(self, index):
        """(x, y, largura, altura) dos pixels com alfa da camada, no documento; None se vazia."""
        out = (C.c_int * 4)()
        return tuple(out) if self.call("layer_content_bounds", index, out) else None

    # ---- refinar seleção (especificacao/24) ----

    @staticmethod
    def _refine_values(options):
        keys = ("radius", "smooth", "feather", "contrast", "shift")
        return (C.c_float * 5)(*[float(options.get(k, 0.0)) for k in keys])

    def refine_preview(self, options, sample_all=False, view=0):
        """Mostra a seleção refinada sem histórico; feche com refine_end."""
        return bool(self.call("refine_preview", self._refine_values(options), int(bool(sample_all)), int(view)))

    def refine_end(self, commit, output=0):
        """Grava (saída: 0 seleção, 1 máscara de camada, 2 nova camada com máscara) ou desfaz a prévia."""
        return bool(self.call("refine_end", int(bool(commit)), int(output)))

    def refine_selection(self, options, sample_all=False, output=0):
        return bool(self.call("selection_refine", self._refine_values(options), int(bool(sample_all)), int(output)))

    # ---- liquefazer (especificacao/25) ----

    def liquify_begin(self):
        """Abre o Liquefazer na camada ativa: (x, y, largura, altura) da prévia no documento, ou None."""
        out = (C.c_int * 4)()
        return tuple(out) if self.call("liquify_begin", out) else None

    def liquify_stroke(self, tool, brush, x0, y0, x1, y1):
        """Segmento do arrasto (coordenadas da prévia); devolve a área da prévia que mudou, ou None."""
        index = LIQUIFY_TOOLS.index(tool) if isinstance(tool, str) else int(tool)
        values = (C.c_float * 3)(float(brush["size"]), float(brush["pressure"]), float(brush["density"]))
        out = (C.c_int * 4)()
        if not self.call("liquify_stroke", index, values, float(x0), float(y0), float(x1), float(y1), out):
            return None
        return tuple(out)

    def liquify_reset(self):
        return bool(self.call("liquify_reset"))

    def liquify_read(self, x, y, width, height):
        """RGBA da área (x, y, largura, altura) da prévia; None fora dela."""
        buffer = C.create_string_buffer(max(1, width * height * 4))
        if not self.call("liquify_read", int(x), int(y), int(width), int(height), buffer, len(buffer)):
            return None
        return buffer.raw

    def liquify_end(self, commit):
        """Confirma (um estado "Liquefazer", misturado pela seleção) ou descarta."""
        return bool(self.call("liquify_end", int(bool(commit))))

    # ---- camadas de forma (especificacao/26) ----

    def shape_add(self, kind, params, color=None, name=""):
        """Nova camada de forma (coordenadas do documento); cor RGBA 0..1 ou None = cor da frente.
        Devolve o índice da camada ou None."""
        kind = SHAPE_KINDS.index(kind) if isinstance(kind, str) else int(kind)
        values = [float(v) for v in params]
        if not values or len(values) > PATH_MAX_VALUES:
            return None
        array = (C.c_float * len(values))(*values)
        rgba = (C.c_float * 4)(*[float(c) for c in color]) if color is not None else None
        index = self.call("shape_add", kind, array, len(values), rgba, name or "")
        return index if index >= 0 else None

    def layer_path(self, index):
        """Caminho da camada de forma (forma serializada, coordenadas do documento) ou None."""
        count = self.call("layer_path", int(index), None, 0)
        if count <= 0:
            return None
        out = (C.c_float * count)()
        if self.call("layer_path", int(index), out, count) != count:
            return None
        return list(out)

    def set_layer_path(self, index, values):
        values = [float(v) for v in values]
        if len(values) < 2 or len(values) > PATH_MAX_VALUES:
            return False
        return bool(self.call("layer_set_path", int(index), (C.c_float * len(values))(*values), len(values)))

    def layer_path_bounds(self, index):
        """Caixa (x0, y0, x1, y1) das âncoras e alças da camada de forma, ou None."""
        values = self.layer_path(index)
        if not values:
            return None
        xs, ys, at = [], [], 2
        for _ in range(int(values[1])):
            count = int(values[at + 1])
            points = values[at + 2:at + 2 + count * 6]
            xs += points[0::2]
            ys += points[1::2]
            at += 2 + count * 6
        return (min(xs), min(ys), max(xs), max(ys)) if xs else None

    def shape_transform(self, points):
        """Leva a caixa do caminho da forma ativa aos quatro cantos (um estado)."""
        return bool(self.call("shape_transform", self._quad(points)))

    def shape_transform_preview(self, points):
        """Ponteiro da composição de prévia da forma transformada ou None; None solta a prévia."""
        return self.call("shape_transform_preview", self._quad(points) if points is not None else None)

    def gradient_stops(self, stops):
        """Paradas da ferramenta Degradê; lista vazia volta às cores da frente e do fundo."""
        stops = _stop_values(stops)
        values = (C.c_float * max(1, len(stops) * 5))(*[value for stop in stops for value in stop])
        return bool(self.call("gradient_stops", len(stops), values))

    @staticmethod
    def _quad(points):
        """Quatro pontos (x, y) — sup. esq., sup. dir., inf. dir., inf. esq. — como 8 doubles."""
        flat = [float(value) for point in points for value in point]
        if len(flat) != 8:
            raise ValueError("A transformação por cantos precisa de quatro pontos.")
        return (C.c_double * 8)(*flat)

    def transform_quad(self, points):
        return bool(self.call("transform_quad", self._quad(points)))

    def transform_quad_preview(self, points):
        """Ponteiro da composição de prévia (largura × altura do documento × 4) ou None."""
        return self.call("transform_quad_preview", self._quad(points))

    def transform_selection(self, points):
        return bool(self.call("selection_transform", self._quad(points)))

    def composite_without(self, index):
        """Imagem composta sem a camada `index` (bytes RGBA do tamanho do documento) ou None.
        index < 0 solta a imagem guardada no motor."""
        pointer = self.call("composite_without", int(index))
        if not pointer:
            return None
        doc = self.state()["doc"]
        return C.string_at(pointer, doc["w"] * doc["h"] * 4)

    def lut_load(self, path):
        """Carrega um .cube; devolve o lado da tabela 3D, -entradas de uma 1D ou 0 (o motivo fica na
        mensagem do motor)."""
        return int(self.call("lut_load", str(path)))

    def lut_preview(self, amount):
        """Composição com a tabela aplicada à camada ativa (bytes RGBA) ou None; o documento não muda."""
        amount = float(amount)
        if not math.isfinite(amount):
            return None
        pointer = self.call("lut_preview", max(0.0, min(1.0, amount)))
        if not pointer:
            return None
        doc = self.state()["doc"]
        return C.string_at(pointer, doc["w"] * doc["h"] * 4)

    def lut_apply(self, amount):
        """Aplica a tabela carregada à camada ativa (um estado no histórico)."""
        amount = float(amount)
        return math.isfinite(amount) and 0.0 <= amount <= 1.0 and bool(self.call("lut_apply", amount))

    def put_text_layer(self, index, rgba, width, height, x, y, name, source):
        """Cria (index < 0) ou substitui uma camada de texto. `rgba` é bytes RGBA8888.

        A ABI não recebe o tamanho do buffer: o motor lê largura × altura × 4 bytes,
        então o tamanho é conferido aqui, antes de atravessar a fronteira.
        """
        if width < 1 or height < 1 or len(rgba) != width * height * 4:
            raise ValueError("O buffer RGBA não corresponde às dimensões da camada.")
        return bool(
            self.call(
                "text_layer_put",
                index,
                rgba,
                width,
                height,
                x,
                y,
                name,
                json.dumps(source, ensure_ascii=False),
            )
        )
