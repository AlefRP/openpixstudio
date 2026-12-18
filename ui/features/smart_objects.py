"""Objetos inteligentes (especificacao/32): converter, substituir e exportar o conteúdo.

O motor guarda o original e gera os pixels dele a cada transformação (sem perda
acumulada); aqui ficam só os menus e os diálogos de arquivo. Rasterizar usa a ação
Camada › Rasterizar camada, que já vale para texto e preenchimento.
"""

from pathlib import Path

from PySide6.QtWidgets import QFileDialog
from ui.translations import tr

MENU = "Camada/Objeto inteligente"
OPEN_FILTER = ("Imagens e projetos (*.png *.jpg *.jpeg *.bmp *.tga *.gif *.psd *.psb *.hdr *.tif *.tiff *.pcx "
               "*.wbmp *.pbm *.pgm *.ppm *.pnm *.pam *.pfm *.pic *.pxr *.cin *.dpx *.opx *.apx *.phx);;Todos os arquivos (*)")
EXPORT_FILTER = ("PNG (*.png);;JPEG (*.jpg *.jpeg);;TIFF (*.tif *.tiff);;BMP (*.bmp);;TGA (*.tga);;PSD "
                 "(*.psd);;PCX (*.pcx);;WBMP (*.wbmp);;PNM (*.ppm *.pnm *.pbm *.pgm *.pam *.pfm);;Radiance HDR "
                 "(*.hdr *.pic);;Pixar (*.pxr);;Cineon (*.cin);;DPX (*.dpx)")


def _active(state):
    doc = state.get("doc")
    return doc["layers"][doc["active"]] if doc else None


def can_convert(state):
    """Camada de pixels comum, destravada e que não seja texto."""
    layer = _active(state)
    return bool(layer and layer.get("kind", 0) == 0 and not layer["generated"] and not layer.get("smart")
                and not layer.get("effective_locked", layer["locked"]))


def is_smart(state):
    layer = _active(state)
    return bool(layer and layer.get("smart"))


def can_replace(state):
    layer = _active(state)
    return is_smart(state) and not layer.get("effective_locked", layer["locked"])


def install(window):
    engine = window.engine

    def record(command_id, params=None):
        recorder = getattr(window, "recorder", None)
        if recorder is not None and recorder.active:
            recorder.record(command_id, params)

    def convert():
        if not window._resolve_transform():
            return False
        ok = engine.layer_to_smart()
        if ok:
            record("layer.to_smart")
        window.refresh()
        return ok

    def replace(path=None):
        """Troca o conteúdo pela imagem do arquivo, no mesmo lugar (o motor registra um estado)."""
        if not is_smart(window.data) or not window._resolve_transform():
            return False
        if path is None:
            path, _ = QFileDialog.getOpenFileName(window, tr("Substituir conteúdo"), "", tr(OPEN_FILTER))
        if not path:
            return False
        ok = engine.smart_replace(path)
        if ok:
            record("smart.replace", {"path": str(Path(path).resolve())})
        window.refresh()
        return ok

    def export(path=None):
        """Grava o conteúdo original (formato pela extensão); o documento não muda."""
        layer = _active(window.data)
        if not layer or not layer.get("smart"):
            return False
        if path is None:
            path, _ = QFileDialog.getSaveFileName(window, tr("Exportar conteúdo"), layer["name"] + ".png", tr(EXPORT_FILTER))
        if not path:
            return False
        ok = engine.smart_export(path)
        window.refresh()
        return ok

    window.smart_convert = convert
    window.smart_replace = replace
    window.smart_export = export
    window.add_action(MENU, "smart.convert", "Converter em objeto inteligente", convert, enabled=can_convert)
    window.add_action(MENU, "smart.replace", "Substituir conteúdo…", replace, enabled=can_replace)
    window.add_action(MENU, "smart.export", "Exportar conteúdo…", export, enabled=is_smart)
