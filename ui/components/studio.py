"""Painéis do estúdio: cor, amostras, ajustes, camadas e histórico.

Os sinais levam a intenção do usuário. O estado e as miniaturas vêm do
coordenador (window.py); este componente nunca chama o motor diretamente.
"""

from PySide6.QtCore import Qt, QSize, QPoint, Signal
from PySide6.QtGui import QIcon, QColor, QPixmap
from PySide6.QtWidgets import (
    QAbstractItemView,
    QWidget,
    QDockWidget,
    QSplitter,
    QTabWidget,
    QSizePolicy,
    QListWidgetItem,
    QVBoxLayout,
    QHBoxLayout,
    QComboBox,
    QSpinBox,
    QToolButton,
)
from ui.translations import tr, tr_name
from ui.native import CMD, LAYER_PICK_RANGE, LAYER_PICK_TOGGLE
from ui.style import icon
from ui.components.colors import ColorPanel
from ui.components.common import tool_button
from ui.components.empty_list import EmptyStateList
from ui.components.adjustments import AdjustmentList
from ui.components.swatches import SwatchPanel
from ui.themes import METRICS, SPACE

# Altura inicial de cima (cor/amostras/ajustes) e de baixo (camadas/histórico).
STUDIO_SPLIT = [360, 420]
# Modo, opacidade e cadeado ficam na mesma linha, na altura de campo do design.
LAYER_ROW_HEIGHT = METRICS.field
# Coluna à esquerda do painel Histórico onde fica o marcador do Pincel do histórico;
# coincide com o recuo de uma camada dentro de um grupo.
HISTORY_SOURCE_COLUMN = METRICS.layer_indent
# Largura mínima do painel antes de ele atrapalhar a área do documento, e largura do
# campo de opacidade ao lado do modo de fusão: não vêm do design, são folga de layout.
PANEL_MIN_WIDTH = 240
OPACITY_WIDTH = 63


class HistoryList(EmptyStateList):
    """Estados do histórico. A coluna do ícone marca a origem do Pincel do histórico
    (especificacao/19): clicar nela escolhe a origem sem voltar ao estado."""

    sourceClicked = Signal(int)

    def mousePressEvent(self, event):
        item = self.itemAt(event.position().toPoint())
        if item is not None and event.position().x() < HISTORY_SOURCE_COLUMN:
            self.sourceClicked.emit(self.row(item))
            event.accept()
            return
        super().mousePressEvent(event)


class LayerList(EmptyStateList):
    """Lista de camadas com escolha de várias (especificacao/21): Ctrl+clique põe ou tira
    uma camada da escolha e Shift+clique escolhe a faixa a partir da ativa. O motor guarda
    a escolha; a lista só mostra (itens selecionados) e avisa a intenção."""

    layerPicked = Signal(int, int)  # índice da camada, LAYER_PICK_TOGGLE ou LAYER_PICK_RANGE
    # clique simples na camada que já é a ativa, com outras escolhidas: fica só ela
    layerOnly = Signal(int)

    def __init__(self, message):
        super().__init__(message)
        self.setSelectionMode(QAbstractItemView.SelectionMode.ExtendedSelection)

    def mousePressEvent(self, event):
        item = self.itemAt(event.position().toPoint())
        mods = event.modifiers()
        if (item is not None and event.button() == Qt.MouseButton.LeftButton
                and mods & (Qt.KeyboardModifier.ControlModifier | Qt.KeyboardModifier.ShiftModifier)):
            how = LAYER_PICK_TOGGLE if mods & Qt.KeyboardModifier.ControlModifier else LAYER_PICK_RANGE
            self.layerPicked.emit(item.data(Qt.ItemDataRole.UserRole), how)
            event.accept()
            return
        # a caixa de visibilidade à esquerda não mexe na escolha
        only = (item is not None and item is self.currentItem() and event.button() == Qt.MouseButton.LeftButton
                and len(self.selectedItems()) > 1
                and event.position().x() > self.visualItemRect(item).left() + 24)
        super().mousePressEvent(event)
        if only:
            self.layerOnly.emit(item.data(Qt.ItemDataRole.UserRole))


class StudioDock(QDockWidget):
    commandRequested = Signal(int)
    colorChanged = Signal(int, QColor)
    layerSelected = Signal(int)
    layerPicked = Signal(int, int)
    layerPropertyChanged = Signal(int, float)
    layerVisibilityChanged = Signal(int, bool)
    layerRenameRequested = Signal(int, str)
    layerEditRequested = Signal(int)
    layerContextRequested = Signal(int, QPoint)
    historySelected = Signal(int)
    historySourceSelected = Signal(int)
    customSwatchesChanged = Signal(list)

    def __init__(self, state, actions, catalog, *, light=False, parent=None):
        super().__init__(tr("Estúdio"), parent)
        self.data = state
        self.actions = actions
        self.catalog = catalog
        self.light = light
        self.layer_signature = None
        self._syncing = False
        self._collapsed = {}
        self._thumbnail = None
        self.setObjectName("studio")
        self.setMinimumWidth(PANEL_MIN_WIDTH)
        self.setAllowedAreas(
            Qt.DockWidgetArea.LeftDockWidgetArea | Qt.DockWidgetArea.RightDockWidgetArea
        )
        self.splitter = QSplitter(Qt.Orientation.Vertical)
        self.splitter.setChildrenCollapsible(False)
        self.splitter.setHandleWidth(METRICS.hairline + 2 * METRICS.accent_bar)
        upper = QTabWidget()
        self.color_tabs = upper  # ui/features/doc_panels.py acrescenta o Navegador
        upper.setObjectName("studioColorTabs")
        upper.setMinimumHeight(195)  # altura mínima útil de cor/amostras/ajustes
        self.color_panel = ColorPanel()
        self.color_panel.changed.connect(self.color_changed)
        upper.addTab(self.color_panel, tr("Cor"))
        self.swatches = SwatchPanel(light=self.light)
        self.swatches.colorPicked.connect(self.color_changed)
        self.swatches.customChanged.connect(self.customSwatchesChanged.emit)
        upper.addTab(self.swatches, tr("Amostras"))
        self.adjustments = AdjustmentList(catalog, light=self.light)
        self.adjustments.commandRequested.connect(self.run)
        upper.addTab(self.adjustments, tr("Ajustes"))
        lower = QTabWidget()
        self.document_tabs = lower
        lower.setObjectName("studioDocumentTabs")
        lower.setMinimumHeight(160)
        self.layers_page = QWidget()
        layout = QVBoxLayout(self.layers_page)
        layout.setContentsMargins(SPACE.x2, SPACE.x3 - 2, SPACE.x2, SPACE.x2)
        layout.setSpacing(SPACE.x2 - 2)
        row = QHBoxLayout()
        self.blend = QComboBox()
        self.blend.addItems([tr(name) for name in self.data["blends"]])
        self.blend.setMinimumWidth(90)
        self.blend.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Fixed)
        self.blend.setFixedHeight(LAYER_ROW_HEIGHT)
        self.blend.activated.connect(lambda v: self.layer_change(4, v))
        row.addWidget(self.blend, 1)
        self.opacity = QSpinBox()
        self.opacity.setRange(0, 100)
        self.opacity.setSuffix(" %")
        self.opacity.setFixedSize(OPACITY_WIDTH, LAYER_ROW_HEIGHT)
        self.opacity.setToolTip(tr("Opacidade da camada"))
        self.opacity.editingFinished.connect(
            lambda: self.layer_change(3, self.opacity.value() / 100)
        )
        row.addWidget(self.opacity)
        self.lock = self.button(
            "lock",
            tr("Bloquear pixels"),
            lambda: self.layer_change(2, int(self.lock.isChecked())),
        )
        self.lock.setCheckable(True)
        self.lock.setFixedSize(LAYER_ROW_HEIGHT, LAYER_ROW_HEIGHT)
        row.addWidget(self.lock)
        layout.addLayout(row)
        self.layers = LayerList(
            tr("Abra uma imagem ou crie um documento para trabalhar com camadas.")
        )
        self.layers.layerPicked.connect(self.layerPicked)
        self.layers.layerOnly.connect(self.layerSelected)
        self.layers.setObjectName("layerList")  # linha de 42 px (folha de estilos)
        self.layers.setIconSize(QSize(METRICS.layer_thumb_w, METRICS.layer_thumb_h))
        self.layers.setSpacing(0)
        self.layers.currentRowChanged.connect(self.select_layer)
        self.layers.itemChanged.connect(self.visibility_changed)
        self.layers.itemDoubleClicked.connect(self.activate_layer)
        self.layers.setContextMenuPolicy(Qt.ContextMenuPolicy.CustomContextMenu)
        self.layers.customContextMenuRequested.connect(self.layer_context)
        layout.addWidget(self.layers, 1)
        row = QHBoxLayout()
        row.setSpacing(0)
        self.layer_footer = row
        self.layer_actions = []
        for ic, cmd in [
            ("plus", "LAYER_NEW"),
            ("copy", "LAYER_DUPLICATE"),
            ("arrow-up", "LAYER_RAISE"),
            ("arrow-down", "LAYER_LOWER"),
            ("git-merge", "LAYER_MERGE_DOWN"),
            ("trash", "LAYER_DELETE"),
        ]:
            b = self.button(
                ic,
                self.actions[CMD[cmd]].text(),
                lambda checked=False, c=cmd: self.run(CMD[c]),
            )
            self.layer_actions.append((b, CMD[cmd]))
            row.addWidget(b)
        layout.addLayout(row)
        lower.addTab(self.layers_page, tr("Camadas"))
        self.history = HistoryList(tr("As alterações do documento aparecem aqui."))
        self.history.currentRowChanged.connect(self.goto_history)
        self.history.sourceClicked.connect(self.historySourceSelected)
        lower.addTab(self.history, tr("Histórico"))
        self.splitter.addWidget(upper)
        self.splitter.addWidget(lower)
        self.splitter.setStretchFactor(0, 0)
        self.splitter.setStretchFactor(1, 1)
        self.splitter.setSizes(STUDIO_SPLIT)
        self.setWidget(self.splitter)

    def button(self, name, tooltip, callback):
        return tool_button(name, tooltip, callback, light=self.light)

    def invalidate(self):
        self.layer_signature = None
        self.swatches.set_light(self.light)
        self.adjustments.set_light(self.light)

    def run(self, command):
        self.commandRequested.emit(command)

    def color_changed(self, target, color):
        if not self._syncing:
            self.colorChanged.emit(target, color)

    def select_layer(self, row):
        if not self._syncing and row >= 0:
            self.layerSelected.emit(
                self.layers.item(row).data(Qt.ItemDataRole.UserRole)
            )

    def layer_change(self, operation, value):
        if not self._syncing:
            self.layerPropertyChanged.emit(operation, float(value))

    def visibility_changed(self, item):
        if not self._syncing:
            self.layerVisibilityChanged.emit(
                item.data(Qt.ItemDataRole.UserRole),
                item.checkState() == Qt.CheckState.Checked,
            )

    def rename_layer(self, item):
        self.layerRenameRequested.emit(
            item.data(Qt.ItemDataRole.UserRole), item.data(Qt.ItemDataRole.UserRole + 1)
        )

    def activate_layer(self, item):
        index = item.data(Qt.ItemDataRole.UserRole)
        layer = self.data["doc"]["layers"][index]
        if layer.get("kind", 0) == 1:
            self.toggle_group(index)
        elif layer.get("kind", 0) in (2, 3):  # ajuste ou preenchimento: abre o editor da camada
            self.layerEditRequested.emit(index)
        else:
            self.rename_layer(item)

    def layer_context(self, position):
        item = self.layers.itemAt(position)
        if item is None:
            return
        index = item.data(Qt.ItemDataRole.UserRole)
        # Selection refresh can rebuild the list: retain the index, not the item.
        # Uma camada já escolhida mantém a escolha (vincular, alinhar, excluir juntas).
        if not self.data["doc"]["layers"][index].get("picked"):
            self.layerSelected.emit(index)
        self.layerContextRequested.emit(index, self.layers.viewport().mapToGlobal(position))

    def toggle_group(self, index):
        document = self.data.get("doc")
        if not document or document["layers"][index].get("kind") != 1:
            return
        collapsed = self._collapsed.setdefault(document["id"], set())
        identity = document["layers"][index]["id"]
        collapsed.symmetric_difference_update({identity})
        self.layer_signature = None
        self.sync(self.data, self._thumbnail)

    def add_structure_controls(self, group_action, adjustment_menu):
        """Share registered actions with the compact layer footer."""
        group = self.button("folder-open", group_action.text(), lambda: None)
        group.setDefaultAction(group_action)
        group_action.setIcon(icon("folder-open", self.light))
        group_action.setProperty("iconName", "folder-open")
        group.setFixedWidth(METRICS.small_button)
        adjustment = self.button("sliders-horizontal", tr("Nova camada de ajuste"), lambda: None)
        adjustment.setMenu(adjustment_menu)
        adjustment.setPopupMode(QToolButton.ToolButtonPopupMode.InstantPopup)
        adjustment.setFixedWidth(METRICS.small_button)
        self.layer_footer.insertWidget(0, group)
        self.layer_footer.insertWidget(1, adjustment)
        self.adjustment_button = adjustment

    def goto_history(self, row):
        if not self._syncing and row >= 0:
            self.historySelected.emit(row)

    def sync(self, state, thumbnail):
        """Mostra um retrato do motor; thumbnail(index) devolve um QPixmap próprio."""
        self.data = state
        self._thumbnail = thumbnail
        document = state.get("doc")
        self._syncing = True
        try:
            self.color_panel.sync([state["fg"], state["bg"]])
            self.swatches.sync(state["fg"])
            self.adjustments.sync({c["id"] for c in state["commands"] if c["enabled"]})
            for button, command in self.layer_actions:
                button.setEnabled(self.actions[command].isEnabled())
            signature = (
                (document["id"], document["version"], document["active"], document.get("history_source", 0),
                 tuple(layer.get("picked", 0) for layer in document["layers"]))
                if document else None
            )
            if signature != self.layer_signature or not document:
                self.layer_signature = signature
                self._fill_lists(document, thumbnail)
            for control in (self.blend, self.opacity, self.lock):
                control.setEnabled(bool(document))
            if hasattr(self, "adjustment_button"):
                self.adjustment_button.setEnabled(bool(document))
            self.layers.sync_empty_state()
            self.history.sync_empty_state()
            if not document:  # sem documento: valores neutros, não "0 %"
                self.blend.setCurrentIndex(0)
                self.opacity.setValue(100)
                self.lock.setChecked(False)
            if document:
                layer = document["layers"][document["active"]]
                self.blend.setCurrentIndex(layer["blend"])
                self.opacity.setValue(round(layer["opacity"] * 100))
                self.lock.setChecked(bool(layer["locked"]))
                inherited_lock = layer.get("effective_locked", False) and not layer["locked"]
                self.lock.setEnabled(not inherited_lock)
                self.lock.setToolTip(tr("Bloqueio herdado do grupo") if inherited_lock else tr("Bloquear camada"))
        finally:
            self._syncing = False

    def _fill_lists(self, document, thumbnail):
        self.layers.clear()
        self.history.clear()
        if not document:
            return
        layers = document["layers"]
        collapsed = self._collapsed.setdefault(document["id"], set())
        by_id = {layer.get("id", index + 1): layer for index, layer in enumerate(layers)}
        collapsed.intersection_update(by_id)
        # Undo or a menu can activate a descendant of a collapsed group.
        parent_id = layers[document["active"]].get("parent_id", 0)
        while parent_id in by_id:
            collapsed.discard(parent_id)
            parent_id = by_id[parent_id].get("parent_id", 0)
        children = {}
        for index in reversed(range(len(layers))):
            children.setdefault(layers[index].get("parent_id", 0), []).append(index)

        def visible(parent=0, depth=0):
            for index in children.get(parent, []):
                layer = layers[index]
                yield index, depth
                if layer.get("kind", 0) == 1 and layer["id"] not in collapsed:
                    yield from visible(layer["id"], depth + 1)

        for index, depth in visible():
            layer = document["layers"][index]
            kind = layer.get("kind", 0)
            if kind == 1:
                thumb = icon("folder-open", self.light)
            elif kind == 2:  # camada de ajuste: o ícone do próprio ajuste
                effect = layer.get("adjustment_kind")
                name = "adj-" + self.catalog[effect]["id"] if effect is not None and 0 <= effect < len(self.catalog) else "sliders-horizontal"
                thumb = icon(name, self.light)
            else:
                pixmap = thumbnail(index)
                thumb = QIcon(pixmap)
                thumb.addPixmap(pixmap, QIcon.Mode.Selected)
            branch = ("▸ " if layer["id"] in collapsed else "▾ ") if kind == 1 else ""
            clip = "» " if layer.get("clipped") else ""  # Latin-1: existe em qualquer fonte
            shown = tr_name(layer["name"])
            item = QListWidgetItem(thumb, "    " * depth + branch + clip + shown + layer_badges(layer))
            item.setData(Qt.ItemDataRole.UserRole, index)
            item.setData(Qt.ItemDataRole.UserRole + 1, layer["name"])  # nome sem os selos
            item.setFlags(item.flags() | Qt.ItemFlag.ItemIsUserCheckable)
            item.setCheckState(Qt.CheckState.Checked if layer["visible"] else Qt.CheckState.Unchecked)
            item.setSizeHint(QSize(100, 38 if kind == 1 else 48))
            hint = (tr("Duplo clique para recolher/expandir") if kind == 1 else tr("Duplo clique para editar ajuste") if kind == 2
                    else tr("Duplo clique para editar o preenchimento da forma") if layer.get("shape")
                    else tr("Duplo clique para editar o preenchimento") if kind == 3 else tr("Duplo clique para renomear"))
            if layer.get("smart"):
                size = layer.get("smart_size") or (0, 0)
                hint = tr("Objeto inteligente: original de {w} × {h} px").format(w=size[0], h=size[1]) + "\n" + hint
            item.setToolTip(shown + "\n" + hint + "\n"
                            + tr("Ctrl+clique: escolher várias · Shift+clique: faixa") + "\n"
                            + tr("Botão direito: ações da camada"))
            self.layers.addItem(item)
            if index == document["active"]:
                self.layers.setCurrentItem(item)
        # escolhidas (Ctrl/Shift+clique) aparecem selecionadas junto com a ativa
        for row in range(self.layers.count()):
            item = self.layers.item(row)
            item.setSelected(bool(layers[item.data(Qt.ItemDataRole.UserRole)].get("picked")))
        source = document.get("history_source", 0)
        blank = QPixmap(16, 16)
        blank.fill(Qt.GlobalColor.transparent)
        marker = icon("history-brush", self.light)
        for row, label in enumerate(document["history"]):
            item = QListWidgetItem(marker if row == source else QIcon(blank), label)
            item.setToolTip(
                tr("Origem do Pincel do histórico") if row == source
                else tr("Clique no ícone à esquerda para usar este estado como origem do Pincel do histórico")
            )
            self.history.addItem(item)
        self.history.setCurrentRow(document["history_index"])


def layer_badges(layer):
    """Selos depois do nome: tipo, recorte, estilo (fx), vínculo, bloqueio e máscara."""
    kind = layer.get("kind", 0)
    badges = (tr(" · ajuste") if kind == 2 else tr(" · forma") if layer.get("shape") else " · preenchimento" if kind == 3
              else tr(" · texto") if layer["generated"] else " · inteligente" if layer.get("smart") else "")
    if layer.get("clipped"):
        badges += " · recorte"
    if layer.get("style"):
        badges += " · fx"
    if layer.get("link"):
        badges += tr(" · vínculo {n}").format(n=layer["link"])
    if layer.get("effective_locked", layer["locked"]):
        badges += " · bloqueada"
    if layer["mask"]:
        badges += tr(" · máscara") if layer["mask_enabled"] else tr(" · máscara desativada")
    return badges
