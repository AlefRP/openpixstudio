"""Amostras em arquivo (especificacao/19): carregar .aco/.ase como grupo do painel
AMOSTRAS e salvar "Minhas cores". A leitura e a gravação ficam no motor
(src/io/px_swatch.c); aqui só os diálogos, os nomes e a lembrança dos grupos.
"""

import json
from ui.translations import tr
from pathlib import Path

from PySide6.QtGui import QColor
from PySide6.QtWidgets import QFileDialog

SETTINGS_KEY = "swatch_groups"
FILTER = "Amostras de cor (*.aco *.ase);;Amostras ACO (*.aco);;Amostras ASE (*.ase)"


class SwatchFiles:
    def __init__(self, window):
        self.window = window
        self.panel = window.studio.swatches
        self.panel.loadRequested.connect(lambda: self.load(self._ask_open()))
        self.panel.saveRequested.connect(lambda: self.save(self._ask_save()))
        self.panel.groupsChanged.connect(self._remember)
        window.add_action("Editar/Bibliotecas", "swatches.load", "Carregar amostras…",
                          lambda: self.load(self._ask_open()), separator=True)
        window.add_action("Editar/Bibliotecas", "swatches.save", "Salvar Minhas cores…",
                          lambda: self.save(self._ask_save()), enabled=lambda state: bool(self.panel.grid.custom))
        if window.restore:
            try:
                groups = json.loads(window.settings.value(SETTINGS_KEY, "[]", type=str) or "[]")
            except (TypeError, ValueError):
                groups = []
            self.panel.grid.set_loaded(groups)

    # ---- diálogos (substituídos nos testes) ----

    def _ask_open(self):
        path, _ = QFileDialog.getOpenFileName(self.window, tr("Carregar amostras"), "", tr(FILTER))
        return path or None

    def _ask_save(self):
        path, chosen = QFileDialog.getSaveFileName(self.window, tr("Salvar Minhas cores"), "minhas-cores.aco", tr(FILTER))
        if path and Path(path).suffix.lower() not in (".aco", ".ase"):
            path += ".ase" if "ase" in chosen and "aco" not in chosen else ".aco"
        return path or None

    # ---- ações ----

    def load(self, path):
        """Grupo novo com as cores do arquivo; o nome do grupo usado, ou None."""
        if not path:
            return None
        swatches = self.window.engine.read_swatches(path)
        self.window.refresh()  # o motor diz na barra de status quantas leu, ou por que recusou
        if not swatches:
            return None
        colors = [QColor(*rgb).name() for _, rgb in swatches]
        names = [name for name, _ in swatches]
        return self.panel.grid.add_group(Path(path).stem, colors, names)

    def save(self, path):
        if not path:
            return False
        colors = self.panel.grid.custom
        swatches = [(QColor(c).name().upper(), QColor(c).getRgb()[:3]) for c in colors]
        if Path(path).suffix.lower() not in (".aco", ".ase"):
            path = str(path) + ".aco"
        ok = self.window.engine.write_swatches(path, swatches)
        self.window.refresh()
        return ok

    def _remember(self, groups):
        if self.window.restore:
            self.window.settings.setValue(SETTINGS_KEY, json.dumps(groups, ensure_ascii=False))


def install(window):
    window.swatch_files = SwatchFiles(window)
