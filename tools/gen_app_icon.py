"""Gera PNG, ICO (Windows) e ICNS (macOS) a partir da marca vetorial.

Até 24 px usa assets/brand-16.svg (o O como traço contínuo), até 48 px
assets/brand-small.svg (a grade de pixels) e, acima disso, assets/brand.svg,
que mostra os três subpixels do canto aberto. Os limites estão em ui/brand.py.
O .ico leva todos os tamanhos que o Windows pede de 100% a 250% de escala, para
o sistema nunca ampliar um bitmap menor. Os arquivos saem fora da árvore do projeto (área externa); use
--output-dir para escolher outra pasta. Rode com o Python do ambiente externo.
"""

import argparse
import struct
import sys
from pathlib import Path

from PySide6.QtCore import QBuffer, QByteArray, QIODevice
from PySide6.QtWidgets import QApplication

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from ui.brand import ICON_LARGE, ICON_SMALL, ICON_TINY, render  # noqa: E402
from ui.paths import ARTIFACTS_DIR  # noqa: E402

# 16/20/24/30/32/36/40/48/60/64/72/80/96: ícones pequenos e médios de 100% a 250%; 128/256: Explorer.
SIZES = (16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 128, 256)
PNG_SIZES = (256, 512, 1024)  # prévias, lojas e atalho .desktop; o .ico para em 256 (limite do formato)
# Tipos do .icns que levam PNG (macOS 10.7 em diante): tipo -> lado em pixels.
# Cada ponto tem a variante 1x e a 2x, para o sistema nunca ampliar um bitmap menor.
ICNS_TYPES = {
    b"icp4": 16, b"icp5": 32, b"ic11": 32, b"ic12": 64, b"ic07": 128,
    b"ic13": 256, b"ic08": 256, b"ic14": 512, b"ic09": 512, b"ic10": 1024,
}


def png_bytes(image):
    data = QByteArray()
    buffer = QBuffer(data)
    buffer.open(QIODevice.OpenModeFlag.WriteOnly)
    image.save(buffer, "PNG")
    return bytes(data)


def ico_bytes(images):
    """Arquivo .ico com uma imagem PNG por tamanho (formato aceito desde o Windows Vista)."""
    chunks = [(size, png_bytes(image)) for size, image in images.items()]
    offset = 6 + 16 * len(chunks)
    out = struct.pack("<HHH", 0, 1, len(chunks))
    for size, data in chunks:
        out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    return out + b"".join(data for _, data in chunks)


def icns_bytes(images):
    """Arquivo .icns com uma imagem PNG por tipo (o macOS escolhe a do tamanho pedido)."""
    body = b""
    for kind, size in ICNS_TYPES.items():
        data = png_bytes(images[size])
        body += kind + struct.pack(">I", 8 + len(data)) + data
    return b"icns" + struct.pack(">I", 8 + len(body)) + body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=ARTIFACTS_DIR / "icons")
    args = parser.parse_args()
    output = args.output_dir.expanduser().resolve()
    if output.is_relative_to(ROOT):
        parser.error("Os ícones gerados devem ficar fora da árvore do projeto.")
    output.mkdir(parents=True, exist_ok=True)
    app = QApplication([])  # noqa: F841  (QPixmap precisa de uma aplicação Qt)
    for source in (ICON_LARGE, ICON_SMALL, ICON_TINY):
        if not source.exists():
            raise FileNotFoundError(source)
    images = {size: render(size).toImage() for size in sorted(set(SIZES) | set(PNG_SIZES) | set(ICNS_TYPES.values()))}
    if not images[256].save(str(output / "open-pix-studio.png")):
        raise OSError("Não foi possível gravar a prévia da marca.")
    for size in PNG_SIZES[1:]:
        if not images[size].save(str(output / f"open-pix-studio-{size}.png")):
            raise OSError(f"Não foi possível gravar a marca em {size} px.")
    (output / "open-pix-studio.ico").write_bytes(ico_bytes({size: images[size] for size in SIZES}))
    (output / "open-pix-studio.icns").write_bytes(icns_bytes(images))
    print(f"Marca: ICO com {len(SIZES)} tamanhos (16–256 px), ICNS com {len(ICNS_TYPES)} "
          f"e PNG de 256, 512 e 1024 px em {output}")


if __name__ == "__main__":
    main()
