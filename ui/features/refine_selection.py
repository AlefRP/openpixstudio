"""Refinar seleção (especificacao/24): diálogo com prévia na tela; o filtro fica no C."""

from ui.dialogs.refine_selection import RefineSelectionDialog


def install(window):
    engine = window.engine

    def refine():
        if not window._resolve_transform():
            return

        def preview(options, sample_all, view):
            engine.refine_preview(options, sample_all, view)
            window.refresh()

        dialog = RefineSelectionDialog(window, on_change=preview)
        window.refine_dialog = dialog  # testes e automação
        try:
            dialog.flush()  # mostra a vista escolhida desde já
            accepted = bool(dialog.exec())
            if accepted:
                dialog.flush()
            engine.refine_end(accepted, dialog.output.currentIndex())
        except Exception:
            engine.refine_end(False)
            raise
        finally:
            window.refine_dialog = None
            dialog.deleteLater()
        window.refresh()

    window.add_action("Seleção", "selection.refine", "Refinar seleção…", refine, shortcut="Ctrl+Alt+R",
                      enabled=lambda state: bool(state.get("doc") and state["doc"]["selection"]), separator=True)
    window.refine_dialog = None
