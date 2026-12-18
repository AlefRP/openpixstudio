"""Várias camadas de uma vez (especificacao/21): vincular, alinhar e distribuir as
camadas escolhidas no painel Camadas (Ctrl/Shift+clique). O motor guarda a escolha e
faz a operação; aqui ficam só os menus."""

from ui import native
from ui.translations import tr

ALIGNMENTS = (
    ("left", "Bordas esquerdas"), ("hcenter", "Centros horizontais"), ("right", "Bordas direitas"),
    ("top", "Bordas superiores"), ("vcenter", "Centros verticais"), ("bottom", "Bordas inferiores"),
)


def picked(state):
    doc = state.get("doc")
    return [layer for layer in doc["layers"] if layer.get("picked")] if doc else []


def install(window):
    def run(op, how=0):
        if window._resolve_transform():
            window.engine.call("layers", op, how)
            window.refresh()

    window.add_action("Camada", "layer.link", "Vincular camadas", lambda: run(native.LAYERS_LINK),
                      enabled=lambda s: len(picked(s)) >= 2, separator=True)
    window.add_action("Camada", "layer.unlink", "Desvincular camadas", lambda: run(native.LAYERS_UNLINK),
                      enabled=lambda s: any(layer.get("link") for layer in picked(s)))
    for index, (key, label) in enumerate(ALIGNMENTS):
        window.add_action("Camada/Alinhar camadas escolhidas", "layer.align_picked_" + key, label,
                          lambda i=index: run(native.LAYERS_ALIGN, i), enabled=lambda s: len(picked(s)) >= 2)
    for index, (key, label) in enumerate(ALIGNMENTS):
        window.add_action("Camada/Distribuir camadas escolhidas", "layer.distribute_" + key, label,
                          lambda i=index: run(native.LAYERS_DISTRIBUTE, i), enabled=lambda s: len(picked(s)) >= 3)
