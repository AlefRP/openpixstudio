"""Lote: os mesmos passos em cada imagem de uma pasta (especificacao/20 e 31).

Usado por `openpixstudio-cli batch` e pelo diálogo Arquivo › Automatizar › Lote… Cada arquivo
abre, recebe os passos, é gravado na pasta de saída e fecha sem salvar; um erro para só
aquele arquivo.
"""

from pathlib import Path

INPUT_SUFFIXES = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".tif", ".tiff", ".gif", ".psd", ".psb", ".hdr",
                  ".pic", ".pxr", ".cin", ".dpx", ".pcx", ".wbmp", ".pbm", ".pgm", ".ppm", ".pnm", ".pam", ".pfm",
                  ".opx", ".apx", ".phx"}
# formato de saída sem escolha: o de entrada, se o OpenPix Studio grava; senão PNG
WRITABLE = {".png": ".png", ".jpg": ".jpg", ".jpeg": ".jpg", ".bmp": ".bmp", ".tga": ".tga", ".tif": ".tif",
            ".tiff": ".tif", ".psd": ".psd", ".pcx": ".pcx", ".wbmp": ".wbmp", ".pbm": ".pbm", ".pgm": ".pgm",
            ".ppm": ".ppm", ".pnm": ".pnm", ".pam": ".pam", ".pfm": ".pfm", ".hdr": ".hdr", ".pic": ".pic",
            ".pxr": ".pxr", ".cin": ".cin", ".dpx": ".dpx", ".opx": ".opx"}
OUTPUT_FORMATS = ("png", "jpg", "tif", "bmp", "tga", "psd", "pcx", "wbmp", "pbm", "pgm", "ppm", "pnm", "pam",
                  "pfm", "hdr", "pic", "pxr", "cin", "dpx", "apx")


def input_files(folder):
    """Imagens da pasta (sem subpastas), em ordem de nome."""
    return sorted(p for p in Path(folder).iterdir() if p.is_file() and p.suffix.lower() in INPUT_SUFFIXES)


def output_path(path, target, fmt=None, suffix=""):
    extension = "." + fmt.lstrip(".") if fmt else WRITABLE.get(Path(path).suffix.lower(), ".png")
    return Path(target) / f"{Path(path).stem}{suffix}{extension}"


def save_step(path):
    suffix = Path(path).suffix.lower()
    return {"id": "doc.save" if suffix == ".opx" else "doc.export", "params": {"path": str(path)}}


def process(session, path, steps, output):
    """Abre `path`, roda `steps`, grava `output` e fecha. Devolve {input, ok, output | error}."""
    plan = [{"id": "doc.open", "params": {"path": str(path)}}, *steps, save_step(output)]
    try:
        result = session.batch(plan, stop_on_error=True)
    finally:
        while session.state()["sessions"]:  # um arquivo por vez: fecha sem salvar
            session.engine.call("close", 0, 1)
    entry = {"input": str(path), "ok": result["ok"]}
    if result["ok"]:
        entry["output"] = str(output)
    else:
        bad = next(r for r in result["results"] if not r["ok"])
        # o passo 0 é a abertura; os da ação contam a partir de 1
        entry["error"] = f"passo {bad['step']} ({bad.get('id', '?')}): {bad['error']}"
    return entry
