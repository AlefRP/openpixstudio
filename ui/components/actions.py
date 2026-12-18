"""Ações dos comandos nativos e ponto de extensão para ações só da interface.

Os menus de ajustes e filtros são gerados pelo catálogo do motor: um efeito novo
no C aparece no menu certo sem mudar este arquivo.
"""

from PySide6.QtCore import QObject, Signal
from PySide6.QtGui import QAction, QKeySequence
from PySide6.QtWidgets import QMenuBar
from ui.translations import tr
from ui.native import CMD

MENU_GROUPS = (
    ("Arquivo", "NEW OPEN | SAVE SAVE_AS EXPORT | CLOSE QUIT"),
    ("Editar", "UNDO REDO | CUT COPY PASTE | FILL_FG FILL_BG CLEAR"),
    (
        "Imagem",
        "IMAGE_SIZE CANVAS_SIZE | ROTATE_CW ROTATE_CCW ROTATE_180 | FLIP_H FLIP_V CROP_SELECTION",
    ),
    (
        "Camada",
        "LAYER_NEW LAYER_DUPLICATE LAYER_DELETE | LAYER_RAISE LAYER_LOWER | LAYER_MERGE_DOWN FLATTEN | LAYER_FLIP_H LAYER_FLIP_V",
    ),
    ("Seleção", "SELECT_ALL DESELECT SELECT_INVERT"),
    ("Filtro", ""),
    (
        "Exibir",
        "ZOOM_IN ZOOM_OUT ZOOM_FIT ZOOM_ACTUAL | TOGGLE_PANELS | THEME_DARK THEME_LIGHT",
    ),
    ("Ajuda", "SHORTCUTS ABOUT"),
)
ADJUSTMENT_GROUP = 0  # PX_FXG_ADJUST: vai para Imagem → Ajustes; os demais, para Filtro


class ActionRegistry(QObject):
    """Uma QAction por comando nativo, compartilhada por menus e barras.

    Ações só da interface usam chaves de texto estáveis e um predicado de
    habilitação: acrescentá-las não exige outro ramo no despachante de comandos.
    """

    commandRequested = Signal(int)

    def __init__(self, commands, parent=None):
        super().__init__(parent)
        self.actions = {}
        self._predicates = {}
        for command in commands:
            action = QAction(tr(command["label"]), self)
            if command["key"]:
                action.setShortcut(QKeySequence(command["key"]))
            action.triggered.connect(
                lambda checked=False, key=command["id"]: self.commandRequested.emit(key)
            )
            self.actions[command["id"]] = action

    def register(self, key, label, callback, *, shortcut=None, enabled=None):
        if key in self.actions:
            raise ValueError(f"Action already registered: {key}")
        action = QAction(tr(label), self)
        if shortcut:
            action.setShortcut(QKeySequence(shortcut))
        action.triggered.connect(lambda checked=False: callback())
        self.actions[key] = action
        if enabled is not None:
            self._predicates[key] = enabled
        return action

    def sync(self, state):
        for command in state["commands"]:
            self.actions[command["id"]].setEnabled(bool(command["enabled"]))
        for key, predicate in self._predicates.items():
            self.actions[key].setEnabled(bool(predicate(state)))


class EditorMenuBar(QMenuBar):
    """Menus do editor. Fica dentro da barra de título (components/title_bar.py)."""

    workspaceResetRequested = Signal()

    def __init__(self, registry, catalog, parent=None):
        super().__init__(parent)
        self.menus = {}
        actions = registry.actions
        for title, names in MENU_GROUPS:
            menu = self.addMenu(tr(title))
            self.menus[title] = menu
            if title == "Imagem":
                self._add_effects(self.submenu("Imagem/Ajustes"), actions, catalog, adjustments=True)
                menu.addSeparator()
            elif title == "Filtro":
                self._add_effects(menu, actions, catalog, adjustments=False)
            for name in names.split():
                if name == "|":
                    menu.addSeparator()
                else:
                    menu.addAction(actions[CMD[name]])
            if title == "Exibir":
                menu.addSeparator()
                reset = menu.addAction(tr("Restaurar espaço de trabalho"))
                reset.triggered.connect(self.workspaceResetRequested.emit)

    def _add_effects(self, menu, actions, catalog, *, adjustments):
        """Ajustes numa lista só (com separadores); filtros num submenu por grupo."""
        for effect in catalog:
            if (effect["group"] == ADJUSTMENT_GROUP) != adjustments:
                continue
            target = menu if adjustments else self.submenu("Filtro/" + effect["group_label"])
            if effect["section"] and not target.isEmpty():
                target.addSeparator()
            target.addAction(actions[effect["command"]])

    def submenu(self, path):
        """Menu pelo caminho "Menu/Submenu", criando o submenu na primeira vez.

        O caminho continua em português: é chave interna, usada por
        add_registered_action e pelos testes. Só o título na tela é traduzido.
        """
        if path not in self.menus:
            parent, _, title = path.rpartition("/")
            self.menus[path] = self.submenu(parent).addMenu(tr(title))
        return self.menus[path]

    def add_registered_action(self, menu, action, *, separator=False):
        """Acrescenta a ação a um menu (ex.: "Camada" ou "Camada/Máscara de camada")."""
        target = self.submenu(menu)
        if separator and not target.isEmpty():
            target.addSeparator()
        target.addAction(action)
