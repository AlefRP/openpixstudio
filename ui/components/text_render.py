"""Desenho do texto de uma camada de texto (sem janelas: serve à interface e à CLI).

O Qt desenha o texto (fontes instaladas, acentos, várias linhas) numa imagem RGBA;
o motor guarda os pixels numa camada junto com estes dados, para reabrir e editar.
Precisa de uma QGuiApplication (fontes); widgets não são usados.
"""

from PySide6.QtCore import QRectF, Qt
from PySide6.QtGui import QColor, QFont, QFontMetricsF, QImage, QPainter
from ui.translations import tr

PADDING = 4  # folga em volta do texto, para o antisserrilhado não ser cortado
ALIGNMENTS = (Qt.AlignmentFlag.AlignLeft, Qt.AlignmentFlag.AlignHCenter, Qt.AlignmentFlag.AlignRight)
DEFAULTS = {
    "kind": "text", "text": "", "family": "Segoe UI", "size": 72,
    "bold": False, "italic": False, "color": "#000000", "align": 0,
}


def text_font(spec):
    font = QFont(spec["family"])
    font.setPixelSize(int(spec["size"]))
    font.setBold(bool(spec["bold"]))
    font.setItalic(bool(spec["italic"]))
    return font


def render_text(spec):
    """Desenha o texto e devolve (bytes RGBA8888, largura, altura); None se estiver vazio."""
    text = spec["text"]
    if not text.strip():
        return None
    font = text_font(spec)
    flags = int(ALIGNMENTS[int(spec["align"])] | Qt.AlignmentFlag.AlignTop)
    bounds = QFontMetricsF(font).boundingRect(QRectF(0, 0, 16000, 16000), flags, text)
    width = min(20000, int(bounds.width()) + 2 * PADDING + 2)
    height = min(20000, int(bounds.height()) + 2 * PADDING + 2)
    image = QImage(width, height, QImage.Format.Format_RGBA8888)
    image.fill(Qt.GlobalColor.transparent)
    painter = QPainter(image)
    painter.setRenderHints(QPainter.RenderHint.Antialiasing | QPainter.RenderHint.TextAntialiasing)
    painter.setFont(font)
    painter.setPen(QColor(spec["color"]))
    painter.drawText(QRectF(PADDING, PADDING, width - 2 * PADDING, height - 2 * PADDING), flags, text)
    painter.end()
    # QImage pode alinhar as linhas a 4 bytes; RGBA já tem 4 bytes por pixel, então não sobra espaço.
    return bytes(image.constBits())[: width * height * 4], width, height


def text_layer_name(spec):
    return " ".join(spec["text"].split())[:40] or tr("Texto")
