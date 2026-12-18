"""Bibliotecas de pontas amostradas e de padrões (especificacao/19).

Editar > Definir ponta de pincel / Definir padrão…, a gravação das bibliotecas na
pasta de dados do usuário e as prévias da barra de opções. Os pixels e os
arquivos PNG ficam no motor (ui/native.py); aqui só a pasta, os nomes
e os menus. Sem pasta (janelas de teste), nada é lido nem gravado.
"""

import json
from pathlib import Path

from PySide6.QtCore import QObject, QStandardPaths, Qt
from PySide6.QtGui import QColor, QIcon, QImage, QPainter, QPixmap
from PySide6.QtWidgets import QInputDialog

from ui.themes import tokens
from ui.translations import tr

ICON_SIDE = 32
INDEX_FILE = "padroes.json"


def library_dir():
    """Pasta das bibliotecas na área de dados do usuário."""
    base = QStandardPaths.writableLocation(QStandardPaths.StandardLocation.AppDataLocation)
    return Path(base) / "biblioteca"


class Libraries(QObject):
    def __init__(self, window, folder=None):
        super().__init__(window)
        self.window = window
        self.folder = Path(folder) if folder else None
        window.options.tip_icon = self.tip_icon
        window.options.pattern_icon = self.pattern_icon

        def has_doc(state):
            return "doc" in state

        def tip_in_use(state):
            return state["settings"].get("tip", 0) > 0

        def has_patterns(state):
            return bool(state.get("library", {}).get("patterns"))

        window.add_action("Editar", "edit.define_tip", "Definir ponta de pincel", self.define_tip,
                          enabled=has_doc, separator=True)
        window.add_action("Editar", "edit.define_pattern", "Definir padrão…", self.define_pattern, enabled=has_doc)
        window.add_action("Editar/Bibliotecas", "edit.remove_tip", "Remover a ponta em uso", self.remove_tip,
                          enabled=tip_in_use)
        window.add_action("Editar/Bibliotecas", "edit.remove_pattern", "Remover o padrão em uso", self.remove_pattern,
                          enabled=has_patterns)
        if self.folder:
            self.load()

    # ---- ações ----

    def define_tip(self):
        number = self.window.engine.call("define_tip")
        self.window.refresh()
        if number:
            self.save()
        return number

    def define_pattern(self, name=None):
        if name is None:
            suggested = tr("Padrão {n}").format(
            n=len(self.window.data.get('library', {}).get('patterns', [])) + 1)
            name, ok = QInputDialog.getText(self.window, tr("Definir padrão"), tr("Nome:"), text=suggested)
            if not ok:
                return -1
        index = self.window.engine.call("define_pattern", name.strip())
        self.window.refresh()
        if index >= 0:
            self.save()
        return index

    def remove_tip(self):
        number = self.window.data["settings"].get("tip", 0)
        if number and self.window.engine.call("tip_remove", number):
            self.window.refresh()
            self.save()

    def remove_pattern(self):
        index = self.window.data["settings"].get("pattern", 0)
        if self.window.engine.call("pattern_remove", index):
            self.window.refresh()
            self.save()

    # ---- prévias para a barra de opções ----

    def tip_icon(self, number):
        """Ponta no tom do texto do tema, sobre fundo transparente."""
        gray = self.window.engine.tip_preview(number, ICON_SIDE)
        if gray is None:
            return None
        alpha = QImage(gray, ICON_SIDE, ICON_SIDE, ICON_SIDE, QImage.Format.Format_Alpha8).copy()
        pixmap = QPixmap(ICON_SIDE, ICON_SIDE)
        pixmap.fill(Qt.GlobalColor.transparent)
        painter = QPainter(pixmap)
        painter.fillRect(pixmap.rect(), QColor(tokens(self.window.light).text))
        painter.setCompositionMode(QPainter.CompositionMode.CompositionMode_DestinationIn)
        painter.drawImage(0, 0, alpha)
        painter.end()
        return QIcon(pixmap)

    def pattern_icon(self, index):
        rgba = self.window.engine.pattern_preview(index, ICON_SIDE)
        if rgba is None:
            return None
        image = QImage(rgba, ICON_SIDE, ICON_SIDE, ICON_SIDE * 4, QImage.Format.Format_RGBA8888).copy()
        return QIcon(QPixmap.fromImage(image))

    # ---- disco ----

    def load(self):
        """Carrega o que a pasta tiver; arquivos ilegíveis são ignorados (o motor avisa na barra de status)."""
        engine = self.window.engine
        tips = self.folder / "pontas"
        if tips.is_dir():
            for path in sorted(tips.glob("ponta-*.png")):
                engine.call("tip_load", str(path))
        patterns = self.folder / "padroes"
        try:
            entries = json.loads((patterns / INDEX_FILE).read_text(encoding="utf-8"))
        except (OSError, ValueError):
            entries = []
        for entry in entries if isinstance(entries, list) else []:
            if isinstance(entry, dict) and isinstance(entry.get("file"), str) and isinstance(entry.get("name"), str):
                path = patterns / Path(entry["file"]).name  # só nomes de arquivo, nunca caminhos de fora
                engine.call("pattern_load", str(path), entry["name"][:63])
        self.window.refresh()

    def save(self):
        """Regrava as duas bibliotecas inteiras: são pequenas (até 64 itens cada)."""
        if not self.folder:
            return
        engine, library = self.window.engine, self.window.data.get("library", {"tips": 0, "patterns": []})
        tips = self.folder / "pontas"
        patterns = self.folder / "padroes"
        tips.mkdir(parents=True, exist_ok=True)
        patterns.mkdir(parents=True, exist_ok=True)
        for old in list(tips.glob("ponta-*.png")) + list(patterns.glob("padrao-*.png")):
            old.unlink(missing_ok=True)
        for number in range(1, library["tips"] + 1):
            engine.call("tip_save", number, str(tips / f"ponta-{number:03}.png"))
        entries = []
        for index, name in enumerate(library["patterns"]):
            file_name = f"padrao-{index + 1:03}.png"
            if engine.call("pattern_save", index, str(patterns / file_name)):
                entries.append({"file": file_name, "name": name})
        (patterns / INDEX_FILE).write_text(json.dumps(entries, ensure_ascii=False, indent=1), encoding="utf-8")


def install(window):
    window.libraries = Libraries(window, library_dir() if window.restore else None)
