"""Liquefazer (especificacao/25): abre a janela sobre a camada ativa; o algoritmo fica no C."""

from ui.dialogs.liquify import DEFAULT_BRUSH, LiquifyDialog
from ui.features.content_aware import paintable


def install(window):
    engine = window.engine
    # Ferramenta e pincel voltam como estavam na última vez, enquanto a janela estiver aberta.
    last = {"tool": "push", "brush": dict(DEFAULT_BRUSH)}

    def liquify():
        if not window._resolve_transform():
            return
        doc = engine.state().get("doc")
        area = engine.liquify_begin() if doc else None
        if area is None:  # o motor deixou o motivo na barra de status
            window.refresh()
            return
        committed = False
        dialog = LiquifyDialog(window, engine, area, (doc["w"], doc["h"]), light=window.light,
                               tool=last["tool"], brush=last["brush"])
        window.liquify_dialog = dialog  # testes
        try:
            if dialog.exec():
                committed = engine.liquify_end(True)  # sem traço: nada a gravar
            last["tool"], last["brush"] = dialog.tool(), dialog.brush()
        finally:
            if not committed:
                engine.liquify_end(False)  # sem efeito se já terminou
            window.liquify_dialog = None
            dialog.deleteLater()
        window.refresh()

    window.add_action("Filtro", "filter.liquify", "Liquefazer…", liquify, shortcut="Ctrl+Shift+X",
                      enabled=paintable, separator=True)
    window.liquify_dialog = None
