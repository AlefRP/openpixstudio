"""Identidade do aplicativo: nome exibido, ícone e chave de preferências.

Único lugar da interface com o nome do produto. No código o nome é `openpixstudio`
(biblioteca `openpixstudio_native`, projeto `.opx`); o prefixo C `px_` vem de "Pix".
"""

from functools import lru_cache

from PySide6.QtCore import QRectF, QSettings, Qt
from PySide6.QtGui import QIcon, QPainter, QPixmap
from PySide6.QtSvg import QSvgRenderer

from ui.paths import ROOT

APP_NAME = "OpenPix Studio"
APP_VERSION = "0.22.0"  # igual ao project(VERSION) do CMakeLists.txt
APP_ID = "OpenPixStudio.Studio"  # agrupamento na barra de tarefas do Windows
# Três desenhos da mesma marca, um por faixa de tamanho. Os limites vêm de olhar a
# marca renderizada: a grade de 3×3 só fica nítida a partir de ~32 px (cada quadrado
# tem 10/64 do lado), e os três subpixels do canto aberto, a partir de ~64 px.
ICON_LARGE = ROOT / "assets/brand.svg"  # acima de 48 px: grade com os subpixels R, G e B
ICON_SMALL = ROOT / "assets/brand-small.svg"  # 25 a 48 px: grade com o canto apagado
ICON_TINY = ROOT / "assets/brand-16.svg"  # até 24 px: o O vira um traço contínuo
SMALL_LIMIT = 48
TINY_LIMIT = 24
# Tamanhos do ícone do sistema: 100% a 250% de escala no Windows (16, 20, 24, 30, 32, 36,
# 40, 48, 60, 64, 72, 80, 96) e os grandes do Explorer, da loja e do macOS/Linux.
ICON_SIZES = (16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 128, 256, 512, 1024)
SETTINGS_ORG = "OpenPixStudio"
SETTINGS_APP = "OpenPixStudio"
# Chaves usadas antes das mudanças de nome, da mais recente para a mais antiga; lidas
# uma vez para não perder as preferências de quem já usava o programa.
LEGACY_SETTINGS = (("AlphaPix", "AlphaPix"), ("PhotoX", "Studio"))


def migrate_settings(settings):
    """Copia as preferências da chave antiga mais recente que tiver algo guardado."""
    if settings.allKeys():
        return
    for organization, application in LEGACY_SETTINGS:
        legacy = QSettings(organization, application)
        keys = legacy.allKeys()
        if not keys:
            continue
        for key in keys:
            settings.setValue(key, legacy.value(key))
        settings.sync()
        return


def source_for(pixels):
    """Arquivo da marca desenhado para esse tamanho em pixels físicos."""
    if pixels <= TINY_LIMIT:
        return ICON_TINY
    return ICON_SMALL if pixels <= SMALL_LIMIT else ICON_LARGE


def render(size, ratio=1.0):
    """A marca em `size` px lógicos, nítida na densidade da tela (`ratio`: devicePixelRatio).

    Desenha direto no tamanho físico (ex.: 18 px a 150% = 27 px) com a variante certa para
    ele; ampliar um bitmap de 18 px é o que deixava a marca borrada em telas com escala.
    """
    ratio = ratio if ratio and ratio > 0 else 1.0
    pixels = max(1, round(size * ratio))
    renderer = QSvgRenderer(str(source_for(pixels)))
    pixmap = QPixmap(pixels, pixels)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    painter.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
    renderer.render(painter, QRectF(0, 0, pixels, pixels))
    painter.end()
    pixmap.setDevicePixelRatio(pixels / size)
    return pixmap


@lru_cache(maxsize=1)
def app_icon():
    """Ícone com todos os tamanhos: o sistema escolhe o mais adequado para cada escala."""
    icon = QIcon()
    for size in ICON_SIZES:
        icon.addPixmap(render(size))
    return icon
