"""Abrir recentes, Reverter, Salvar uma cópia e Fechar tudo (especificacao/17); Colocar imagem (20)."""

from pathlib import Path

from PySide6.QtWidgets import QFileDialog, QMessageBox

from ui.translations import tr, tr_message
from ui.brand import APP_NAME

RECENT_LIMIT = 10
PLACE_FILTER = ("Imagens e projetos (*.png *.jpg *.jpeg *.bmp *.tga *.gif *.psd *.psb *.hdr *.tif *.tiff *.pcx "
                "*.wbmp *.pbm *.pgm *.ppm *.pnm *.pam *.pfm *.pic *.pxr *.cin *.dpx *.opx *.apx *.phx);;Todos os arquivos (*)")


def _session(state):
    sessions = state.get("sessions") or []
    return sessions[state["active"]] if sessions and 0 <= state.get("active", -1) < len(sessions) else None


def install(window):
    engine = window.engine
    # Sem restaurar (testes, capturas), a lista vive só na memória: nada vaza para as preferências.
    recent = list(window.settings.value("recent", [], type=list)) if window.restore else []

    def remember(path):
        path = str(Path(path))
        if path in recent:
            recent.remove(path)
        recent.insert(0, path)
        del recent[RECENT_LIMIT:]
        if window.restore:
            window.settings.setValue("recent", recent)
        window.welcome.set_recent(recent)

    window.fileOpened.connect(remember)
    window.fileSaved.connect(lambda path: remember(path) if path.lower().endswith(".opx") else None)

    menu = window.editor_menu.submenu("Arquivo/Abrir recentes")
    window.recent_files = recent
    window.welcome.set_recent(recent)
    window.welcome.recentRequested.connect(lambda path: window.open_files([path]))

    def clear_recent():
        recent.clear()
        if window.restore:
            window.settings.setValue("recent", [])
        window.welcome.set_recent(recent)

    def rebuild():
        menu.clear()
        for path in recent:
            action = menu.addAction(Path(path).name)
            action.setToolTip(path)
            action.triggered.connect(lambda checked=False, p=path: window.open_files([p]))
        if recent:
            menu.addSeparator()
            menu.addAction(tr("Limpar lista"), clear_recent)
        else:
            menu.addAction(tr("Nenhum arquivo recente")).setEnabled(False)

    menu.aboutToShow.connect(rebuild)
    rebuild()

    def save_copy():
        session = _session(window.data)
        if not session or not window._resolve_transform():
            return
        path, _ = QFileDialog.getSaveFileName(
            window, tr("Salvar uma cópia"), str(Path(session["name"]).with_name(Path(session["name"]).stem + tr(" cópia") + ".opx")),
            tr("Projeto {app} (*.opx)").format(app=APP_NAME))
        if path:
            if not Path(path).suffix:
                path += ".opx"
            engine.call("save", path, 2)
            window.refresh()

    def revert():
        session = _session(window.data)
        if not session or not session["path"] or not window._resolve_transform():
            return
        answer = QMessageBox.question(
            window, tr("Reverter"), tr("Descartar as alterações e reabrir “{nome}” do disco?").format(nome=session["name"]),
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.Cancel, QMessageBox.StandardButton.Cancel)
        if answer != QMessageBox.StandardButton.Yes:
            return
        path = session["path"]
        engine.call("close", window.data["active"], 1)
        if not engine.call("open", path):
            state = engine.state()
            QMessageBox.warning(window, APP_NAME, tr_message(
                state["message"], state.get("message_format"), state.get("message_args") or []))
        window.refresh()

    def place(path=None):
        """Imagem do disco como camada nova, centralizada (o motor achata e registra um estado)."""
        if not _session(window.data) or not window._resolve_transform():
            return
        if path is None:
            path, _ = QFileDialog.getOpenFileName(window, tr("Colocar imagem"), "", tr(PLACE_FILTER))
        if path:
            engine.place(path)
            window.refresh()

    window.place_image = place

    def close_all():
        for index in reversed(range(len(window.data.get("sessions", [])))):
            if not window.close_document(index):
                return

    window.add_action("Arquivo", "file.save_copy", "Salvar uma cópia…", save_copy, shortcut="Ctrl+Alt+S",
                      enabled=lambda state: _session(state) is not None, separator=True)
    window.add_action("Arquivo", "file.place", "Colocar imagem…", place,
                      enabled=lambda state: _session(state) is not None)
    window.add_action("Arquivo", "file.revert", "Reverter", revert, shortcut="F12",
                      enabled=lambda state: bool(_session(state) and _session(state)["path"] and _session(state)["dirty"]))
    window.add_action("Arquivo", "file.close_all", "Fechar tudo", close_all, shortcut="Ctrl+Alt+W",
                      enabled=lambda state: bool(state.get("sessions")))
