"""Predefinições de pincel (especificacao/19): conjuntos nomeados de tamanho, dureza,
opacidade, fluxo, espaçamento, ponta, suavização e pressão.

As de fábrica não saem; as do usuário ficam em "predefinicoes-pincel.json" na pasta
das bibliotecas. Aplicar só envia os valores ao motor (Engine.call("setting")), para o pincel
da ferramenta ativa; uma ponta amostrada que não existe mais volta à redonda.
"""

import json
import os
from pathlib import Path

from PySide6.QtWidgets import QInputDialog

from ui.translations import tr
from ui.features.libraries import library_dir

FILE_NAME = "predefinicoes-pincel.json"
KEYS = ("size", "hardness", "opacity", "flow", "spacing", "angle", "roundness", "min_size", "smoothing",
        "pressure_size", "pressure_opacity", "tip")
MAX_PRESETS = 200

BUILT_IN = (
    ("Redondo duro, 10 px", {"size": 10, "hardness": 1.0, "opacity": 1.0, "flow": 1.0, "spacing": 0.1}),
    ("Redondo suave, 40 px", {"size": 40, "hardness": 0.0, "opacity": 1.0, "flow": 1.0, "spacing": 0.1}),
    ("Aerógrafo, 80 px", {"size": 80, "hardness": 0.0, "opacity": 1.0, "flow": 0.1, "spacing": 0.05}),
    ("Pena fina, 6 px", {"size": 6, "hardness": 0.9, "roundness": 0.35, "angle": 45, "pressure_size": 1,
                          "min_size": 0.2, "spacing": 0.05}),
    ("Esboço com pressão, 14 px", {"size": 14, "hardness": 0.6, "opacity": 0.85, "pressure_size": 1,
                                   "pressure_opacity": 1, "smoothing": 0.3}),
)


def _clean(values):
    """Só chaves conhecidas com números finitos."""
    result = {}
    for key in KEYS:
        value = values.get(key) if isinstance(values, dict) else None
        if isinstance(value, bool):
            value = int(value)
        if isinstance(value, (int, float)) and value == value and abs(value) != float("inf"):
            result[key] = value
    return result


class BrushPresets:
    def __init__(self, window, folder=None):
        self.window = window
        self.folder = Path(folder) if folder else None
        self.user = []  # [(nome, valores)]
        window.options.preset_menu = self.fill_menu
        window.options.invalidate()
        if self.folder:
            self.load()

    def presets(self):
        return list(BUILT_IN) + self.user

    # ---- menu da barra de opções ----

    def fill_menu(self, menu, tool):
        for index, (name, _) in enumerate(self.presets()):
            if index == len(BUILT_IN) and self.user:
                menu.addSeparator()
            # Os de fábrica são chave; os do usuário voltam intactos de tr().
            menu.addAction(tr(name) if index < len(BUILT_IN) else name,
                           lambda i=index: self.apply(i))
        menu.addSeparator()
        menu.addAction(tr("Salvar o pincel atual…"), self.ask_save)
        if self.user:
            remove = menu.addMenu(tr("Remover"))
            for index, (name, _) in enumerate(self.user):
                remove.addAction(name, lambda i=index: self.remove(i))

    # ---- ações ----

    def apply(self, index):
        presets = self.presets()
        if not 0 <= index < len(presets):
            return False
        values = dict(presets[index][1])
        tips = self.window.data.get("library", {}).get("tips", 0)
        if "tip" in values and not 0 <= int(values["tip"]) <= tips:
            values["tip"] = 0
        values.setdefault("tip", 0)
        for key, value in values.items():
            self.window.engine.call("setting", key, float(value))
        self.window.refresh()
        return True

    def ask_save(self):
        name, ok = QInputDialog.getText(self.window, tr("Salvar predefinição"), tr("Nome da predefinição:"))
        if ok:
            self.save_current(name)

    def save_current(self, name):
        name = " ".join(str(name).split())[:60]
        if not name or len(self.user) >= MAX_PRESETS:
            return False
        values = _clean(self.window.engine.state()["settings"])
        self.user = [entry for entry in self.user if entry[0] != name] + [(name, values)]
        self.save()
        return True

    def remove(self, index):
        if 0 <= index < len(self.user):
            del self.user[index]
            self.save()

    # ---- disco ----

    def load(self):
        try:
            data = json.loads((self.folder / FILE_NAME).read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return
        entries = data.get("presets", []) if isinstance(data, dict) else []
        self.user = []
        for entry in entries[:MAX_PRESETS]:
            if isinstance(entry, dict) and isinstance(entry.get("name"), str) and entry["name"].strip():
                self.user.append((entry["name"].strip()[:60], _clean(entry.get("values"))))

    def save(self):
        if not self.folder:
            return
        self.folder.mkdir(parents=True, exist_ok=True)
        target = self.folder / FILE_NAME
        temporary = target.with_suffix(".tmp")
        data = {"presets": [{"name": name, "values": values} for name, values in self.user]}
        temporary.write_text(json.dumps(data, ensure_ascii=False, indent=1), encoding="utf-8")
        os.replace(temporary, target)


def install(window):
    window.brush_presets = BrushPresets(window, library_dir() if window.restore else None)
