"""Editor de degradê da ferramenta Degradê (especificacao/19).

A barra de opções pede o editor; aqui ficam só o diálogo e a entrega das
paradas ao motor, que desenha o degradê.
"""

from ui.dialogs.gradient import GradientDialog
from ui.components.tool_options import tool_gradient


def edit_tool_gradient(window):
    """Abre o editor com as paradas atuais; Aplicar entrega ao motor. True se mudou."""
    state = window.data
    stops = state["settings"].get("gradient_stops") or tool_gradient(state)
    dialog = GradientDialog(window, stops, window.light, state.get("fg", (0, 0, 0)), state.get("bg", (255, 255, 255)))
    try:
        if not dialog.exec():
            return False
        ok = window.engine.gradient_stops(dialog.result_stops())
    finally:
        dialog.deleteLater()
    window.options.invalidate()
    window.refresh()
    return ok


def install(window):
    window.options.gradientEditRequested.connect(lambda: edit_tool_gradient(window))
