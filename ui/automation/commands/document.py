"""Comandos de documento e de histórico: `doc.*` e `history.*`.

Criar, abrir, salvar, salvar cópia, exportar, fechar e ativar documentos; inspecionar,
ler pixels e gerar a prévia PNG; desfazer, refazer e voltar a um estado do histórico.
Os caminhos são conferidos pela sessão (`_path`), que recusa os que estiverem fora das
pastas autorizadas.
"""

from pathlib import Path
from ui.automation.commands.common import (
    EXPORT_EXTENSIONS,
    MAX_SIDE,
    OPEN_EXTENSIONS,
    PROJECT_EXTENSIONS,
    hex_color,
    native_command,
)
from ui.automation.schema import Command, CommandError, Param


def build(session):
    """Os comandos desta família, na ordem do catálogo."""
    group = "documento"
    backgrounds = ("white", "black", "transparent", "foreground", "background")

    def new(session, v):
        state = session.state()
        color = {"white": (255, 255, 255, 255), "black": (0, 0, 0, 255), "transparent": (255, 255, 255, 0),
                 "foreground": (*state["fg"][:3], 255), "background": (*state["bg"][:3], 255)}[v["background"]]
        import ui.native as native
        if "new_document" in native._SIGNATURES:  # motor com fundo, resolução e nome
            ok = session.engine.call("new_document", v["width"], v["height"], *color, float(v["ppi"]),
                                     v.get("name", ""))
            session._require(ok, "doc.new")
        else:
            if v["background"] not in ("white", "transparent") or v.get("name") or v["ppi"] != 72:
                raise CommandError("este motor só cria fundo branco ou transparente, 72 ppi e nome automático")
            session.engine.call("new", v["width"], v["height"], int(v["background"] == "transparent"))
        session._actual_zoom()
        return {"document": session.state()["active"]}

    def open_(session, v):
        path = session._path(v["path"], write=False, extensions=OPEN_EXTENSIONS)
        session._require(session.engine.call("open", path), f"abrir {path}")
        session._actual_zoom()
        return {"document": session.state()["active"], "path": path}

    def save(session, v):
        state = session._doc()
        current = state["sessions"][state["active"]].get("path")
        target = v.get("path") or current
        if not target:
            raise CommandError("documento sem arquivo: informe `path` (.opx)")
        path = session._path(target, write=True, extensions=PROJECT_EXTENSIONS)
        session._require(session.engine.call("save", path, 0), f"salvar {path}")
        return {"path": path}

    def save_copy(session, v):
        path = session._path(v["path"], write=True, extensions=PROJECT_EXTENSIONS)
        session._require(session.engine.call("save", path, 2), f"salvar cópia {path}")
        return {"path": path}

    def export(session, v):
        path = session._path(v["path"], write=True, extensions=EXPORT_EXTENSIONS)
        import ui.native as native
        extra = {k: v[k] for k in ("quality", "width", "height", "resample", "transparent", "depth") if k in v}
        if "export" in native._SIGNATURES:  # motor com opções de exportação
            doc = session._doc()["doc"]
            formats = {".png": 0, ".jpg": 1, ".jpeg": 1, ".tif": 2, ".tiff": 2, ".bmp": 3, ".tga": 4, ".psd": 5,
                       ".pcx": 6, ".wbmp": 7, ".pbm": 8, ".pgm": 8, ".ppm": 8, ".pnm": 8, ".pam": 8, ".pfm": 8,
                       ".hdr": 9, ".pic": 9, ".pxr": 10, ".cin": 11, ".dpx": 12}
            resample = {"nearest": 0, "bilinear": 1, "bicubic": 2}[v.get("resample", "bicubic")]
            width, height = v.get("width", 0), v.get("height", 0)
            if bool(width) != bool(height):  # um lado só: o outro acompanha a proporção
                width = width or max(1, round(height * doc["w"] / doc["h"]))
                height = height or max(1, round(width * doc["h"] / doc["w"]))
            fmt = formats[Path(path).suffix.lower()]
            depth = v.get("depth", 8)
            if depth not in (8, 16):
                raise CommandError("`depth` precisa ser 8 ou 16")
            if depth == 16 and fmt not in native.DEPTH16_FORMATS:
                raise CommandError("16 bits por canal só em .png, .tif/.tiff e .psd")
            ok = session.engine.call("export", path, fmt, v.get("quality", 90),
                                     width, height, resample, int(v.get("transparent", True)), depth)
        else:
            if extra:
                raise CommandError("este motor exporta sem opções: use só `path`")
            ok = session.engine.call("save", path, 1)
        session._require(ok, f"exportar {path}")
        return {"path": path}

    def close(session, v):
        state = session._doc()
        index = v.get("index", state["active"])
        if not 0 <= index < len(state["sessions"]):
            raise CommandError(f"`index` fora da lista de documentos (0..{len(state['sessions']) - 1})")
        if state["sessions"][index].get("dirty") and session.live:
            raise CommandError("na janela aberta, um documento com alterações não salvas só fecha pelo usuário; "
                               "salve antes (doc.save)")
        if state["sessions"][index].get("dirty") and not v["force"]:
            raise CommandError("o documento tem alterações não salvas; salve antes ou use force=true")
        session._require(session.engine.call("close", index, 1), "fechar")

    def activate(session, v):
        state = session._doc()
        if not 0 <= v["index"] < len(state["sessions"]):
            raise CommandError(f"`index` fora da lista de documentos (0..{len(state['sessions']) - 1})")
        session.engine.call("activate", v["index"])
        session._actual_zoom()

    def pixel(session, v):
        rgba, width, height = session.composite()
        x, y = v["x"], v["y"]
        if not (0 <= x < width and 0 <= y < height):
            raise CommandError(f"ponto fora do documento ({width} × {height})")
        offset = (y * width + x) * 4
        r, g, b, a = rgba[offset:offset + 4]
        return {"rgba": [r, g, b, a], "hex": hex_color((r, g, b))}

    def preview(session, v):
        data, width, height = session.preview_png(v["max_side"])
        path = session._path(v["path"], write=True, extensions={".png"})
        Path(path).write_bytes(data)
        return {"path": path, "width": width, "height": height}

    size = (Param("width", "int", "largura em pixels", True, minimum=1, maximum=MAX_SIDE),
            Param("height", "int", "altura em pixels", True, minimum=1, maximum=MAX_SIDE))
    yield Command("doc.new", "Novo documento", new, size + (
        Param("background", "enum", "cor de fundo", default="white", choices=backgrounds),
        Param("ppi", "number", "resolução", default=72, minimum=1, maximum=10000),
        Param("name", "string", "nome do documento (vazio = automático)")), group=group, needs_document=False)
    yield Command("doc.open", "Abrir imagem ou projeto", open_, (Param("path", "path", "arquivo", True),),
                  group=group, needs_document=False)
    yield Command("doc.save", "Salvar projeto (.opx)", save, (Param("path", "path", "arquivo .opx; sem ele, o atual"),),
                  group=group, writes_files=True)
    yield Command("doc.save_copy", "Salvar uma cópia (.opx)", save_copy, (Param("path", "path", "arquivo .opx", True),),
                  group=group, writes_files=True)
    yield Command("doc.export", "Exportar como imagem", export, (
        Param("path", "path", "arquivo: .png, .jpg, .tif, .bmp, .tga, .psd (com camadas), .pcx, .wbmp ou "
                              ".pbm/.pgm/.ppm/.pnm/.pam/.pfm, .hdr/.pic, .pxr, .cin ou .dpx; o formato vem da "
                              "extensão", True),
        Param("quality", "int", "qualidade JPEG", minimum=1, maximum=100),
        Param("width", "int", "largura final (reamostra)", minimum=1, maximum=MAX_SIDE),
        Param("height", "int", "altura final (reamostra)", minimum=1, maximum=MAX_SIDE),
        Param("resample", "enum", "reamostragem", choices=("bicubic", "bilinear", "nearest")),
        Param("transparent", "bool", "manter transparência (false: fundo branco)"),
        Param("depth", "int", "bits por canal no arquivo: 8 ou 16 (16 só em PNG, TIFF e PSD; a edição é em 8)",
              minimum=8, maximum=16)),
        group=group, writes_files=True)
    yield Command("doc.close", "Fechar documento", close, (
        Param("index", "int", "documento (padrão: o ativo)", minimum=0),
        Param("force", "bool", "fechar mesmo com alterações não salvas", default=False)), group=group)
    yield Command("doc.activate", "Ativar documento", activate, (Param("index", "int", "documento", True, minimum=0),),
                  group=group)
    yield Command("doc.inspect", "Inspecionar documentos, camadas e histórico", lambda s, v: s.inspect(),
                  group=group, needs_document=False)
    yield Command("doc.pixel", "Cor de um pixel da composição", pixel, (
        Param("x", "int", "coluna", True, minimum=0), Param("y", "int", "linha", True, minimum=0)), group=group)
    yield Command("doc.preview", "Gravar prévia PNG da composição", preview, (
        Param("path", "path", "arquivo .png", True),
        Param("max_side", "int", "maior lado da prévia", default=1024, minimum=16, maximum=4096)),
        group=group, writes_files=True)
    yield Command("history.goto", "Ir para um estado do histórico", lambda s, v: s.engine.call("history", v["index"]),
                  (Param("index", "int", "posição em doc.inspect.history", True, minimum=0),), group="histórico")
    yield native_command("history.undo", "UNDO", "Desfazer", "histórico")
    yield native_command("history.redo", "REDO", "Refazer", "histórico")
