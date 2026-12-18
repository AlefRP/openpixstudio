"""Navegador/Info e Canais no painel lateral (especificacao/21).

Liga os componentes ui/components/navigator.py e channels_panel.py ao motor: o
Navegador muda zoom e centro da vista (chamada "view" do motor), o Info lê a cor da composição já
copiada pela área de desenho e o painel Canais carrega um canal como seleção.
"""

from PySide6.QtGui import QImage

from ui.translations import tr
from ui import native
from ui.components.channels_panel import COMPOSITE, ChannelsPanel
from ui.components.navigator import NavigatorPanel, image_point


def channel_mask(image, row):
    """Bytes (largura × altura) do canal: 0 luminosidade, 1..3 vermelho, verde e azul."""
    if image.isNull():
        return None
    width, height = image.width(), image.height()
    if row == 0:
        gray = image.convertToFormat(QImage.Format.Format_Grayscale8)
        stride, data = gray.bytesPerLine(), bytes(gray.constBits())
        if stride == width:
            return data[: width * height]
        return b"".join(data[y * stride: y * stride + width] for y in range(height))
    rgba = image.convertToFormat(QImage.Format.Format_RGBA8888)
    return bytes(rgba.constBits())[: width * height * 4][row - 1::4]


def install(window):
    engine, canvas = window.engine, window.canvas
    navigator = NavigatorPanel(light=window.light)
    channels = ChannelsPanel(light=window.light)
    window.studio.color_tabs.addTab(navigator, tr("Navegador"))
    window.studio.document_tabs.insertTab(1, channels, tr("Canais"))
    window.navigator, window.channels_panel = navigator, channels
    theme = {"light": window.light}

    def viewport():
        return max(1, canvas.width() - 20), max(1, canvas.height() - 20)

    def sync(state):
        if theme["light"] != window.light:
            theme["light"] = window.light
            navigator.set_light(window.light)
            channels.set_light(window.light)
        image = canvas.image if state.get("doc") else None
        navigator.sync(state, image, viewport())
        channels.sync(state, image)

    def pointer(position):
        point = image_point(window.data, position.x(), position.y()) if position is not None else None
        color = None
        if point is not None:
            x, y = int(point.x() // 1), int(point.y() // 1)
            image = canvas.image
            if 0 <= x < image.width() and 0 <= y < image.height():
                color = image.pixelColor(x, y)
        navigator.show_pointer(point, color)

    def set_view(zoom, x, y):
        if window.data.get("doc"):
            engine.call("view", zoom, x, y)
            window.refresh()

    def load_channel(row):
        if row < 0 or not window.data.get("doc") or not window._resolve_transform():
            return
        if row < len(COMPOSITE):
            image = canvas.image
            mask = channel_mask(image, row)
            if mask is not None:
                engine.set_selection_mask(mask, image.width(), image.height(), native.SEL_REPLACE)
        else:
            engine.call("channel", native.CHANNEL_LOAD, row - len(COMPOSITE), native.SEL_REPLACE, 0, None)
        window.refresh()

    def delete_channel(index):
        if index >= 0 and window._resolve_transform():
            engine.call("channel", native.CHANNEL_DELETE, index, 0, 0, None)
            window.refresh()

    navigator.viewRequested.connect(set_view)
    channels.loadRequested.connect(load_channel)
    channels.saveRequested.connect(lambda: window.registry.actions["channel.save"].trigger())
    channels.deleteRequested.connect(delete_channel)
    canvas.hovered.connect(pointer)
    window.stateRefreshed.connect(sync)
    sync(window.data)
