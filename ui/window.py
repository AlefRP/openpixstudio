"""Coordenador do aplicativo (OpenPix Studio).

Presentation lives in components. Window translates their intent signals into
native editor operations and owns desktop dialogs and application lifecycle.
"""

import ctypes as C
import sys
from pathlib import Path
from PySide6.QtCore import QEvent, Qt, QSettings, Signal
from PySide6.QtGui import QImage, QPainter, QPixmap, QColor
from PySide6.QtWidgets import (
    QApplication,
    QMainWindow,
    QFileDialog,
    QMessageBox,
    QInputDialog,
)
from ui.translations import tr, tr_message, tr_name
from ui.native import CMD, DIALOG_EFFECT, DIALOG_MESSAGE, EXPORT_FORMATS, MAX_DIMENSION, THUMB_SIZE
from ui.dialogs.document import new_document_dialog, size_dialog
from ui.dialogs.export import export_dialog
from ui.dialogs.effects import effect_dialog
from ui.style import checker_brush, theme
from ui.components.actions import ActionRegistry, EditorMenuBar
from ui.components.common import refresh_icons
from ui.components.tool_options import ToolOptionsBar
from ui.components.workspace import DocumentWorkspace
from ui.components.studio import STUDIO_SPLIT, StudioDock
from ui.components.status import DocumentStatusBar
from ui.components.title_bar import FramelessResizer, NativeCaptionTheme, TitleBar, polish_native_frame
from ui.brand import APP_NAME, SETTINGS_APP, SETTINGS_ORG, app_icon, migrate_settings
from ui.features import install_features
from ui.themes import METRICS, SPACE, tokens


class Window(QMainWindow):
    stateRefreshed = Signal(dict)
    fileOpened = Signal(str)  # caminho aberto com sucesso (arquivos recentes)
    fileSaved = Signal(str)   # projeto salvo com sucesso

    def __init__(self, engine, restore=True):
        super().__init__()
        self.engine = engine
        self.restore = restore
        self.settings = QSettings(SETTINGS_ORG, SETTINGS_APP)
        if restore:
            migrate_settings(self.settings)
        self.light = (
            self.settings.value("light", False, type=bool) if restore else False
        )
        self.data = engine.state()
        self.refreshing = False
        self._refresh_pending = False  # pedido de refresh durante um refresh: refaz no fim
        self._ready = False
        # Diálogos usam a moldura do sistema: a barra de título deles segue o tema atual.
        self.caption_theme = NativeCaptionTheme(lambda: self.light, self)
        QApplication.instance().installEventFilter(self.caption_theme)
        self.setWindowTitle(APP_NAME)
        self.setWindowIcon(app_icon())
        self.resize(1440, 900)
        self.setMinimumSize(640, 480)
        self.setAcceptDrops(True)
        self.setDockOptions(
            QMainWindow.DockOption.AllowNestedDocks
            | QMainWindow.DockOption.AllowTabbedDocks
            | QMainWindow.DockOption.AnimatedDocks
        )
        self.recorder = None  # gravação de ações (ui/features/actions.py)
        self.registry = ActionRegistry(self.data["commands"], self)
        self.actions = self.registry.actions
        self.registry.commandRequested.connect(self.run)
        self.editor_menu = EditorMenuBar(self.registry, engine.catalog(), parent=self)
        self.editor_menu.workspaceResetRequested.connect(self.reset_workspace)
        self._install_title_bar()
        self.options = ToolOptionsBar(self.actions, engine.settings(), self)
        self.options.settingChanged.connect(self.set_setting)
        self.options.toolRequested.connect(self.choose_tool)
        self.addToolBar(self.options)
        self.workspace = DocumentWorkspace(engine, light=self.light, parent=self)
        self.workspace.documentActivated.connect(self.activate)
        self.workspace.documentCloseRequested.connect(self.close_document)
        self.workspace.commandRequested.connect(self.run)
        self.workspace.presetRequested.connect(self.new_document)
        self.workspace.changed.connect(self.refresh)
        self.workspace.tool_palette.toolRequested.connect(self.choose_tool)
        self.workspace.tool_palette.foregroundRequested.connect(self.choose_foreground)
        self.workspace.tool_palette.backgroundRequested.connect(self.choose_background)
        self.workspace.tool_palette.swapRequested.connect(
            lambda: self.native_key(ord("X"))
        )
        self.setCentralWidget(self.workspace)
        self.studio = StudioDock(self.data, self.actions, engine.catalog(), light=self.light, parent=self)
        self.studio.commandRequested.connect(self.run)
        self.studio.colorChanged.connect(self.color_changed)
        self.studio.layerSelected.connect(self.select_layer_index)
        self.studio.layerPicked.connect(self.pick_layer_index)
        self.studio.layerPropertyChanged.connect(self.layer_change)
        self.studio.layerVisibilityChanged.connect(self.set_layer_visibility)
        self.studio.layerRenameRequested.connect(self.rename_layer_at)
        self.studio.historySelected.connect(self.goto_history)
        self.studio.historySourceSelected.connect(self.set_history_source)
        self.studio.customSwatchesChanged.connect(self._save_custom_swatches)
        if restore:
            self.studio.swatches.grid.set_custom(self.settings.value("swatches", [], type=list))
        self.addDockWidget(Qt.DockWidgetArea.RightDockWidgetArea, self.studio)
        self.resizeDocks([self.studio], [METRICS.panel], Qt.Orientation.Horizontal)  # 304 px do design
        self.document_status = DocumentStatusBar(self)
        self.document_status.fitRequested.connect(lambda: self.run(CMD["ZOOM_FIT"]))
        self.setStatusBar(self.document_status)
        self._expose_workspace_widgets()
        install_features(self)  # texto, transformar, máscara e modificar seleção
        self._ready = True
        self.set_theme(self.light)
        if restore:
            if self.settings.contains("geometry"):
                self.restoreGeometry(self.settings.value("geometry"))
            if self.settings.contains("layout"):
                self.restoreState(self.settings.value("layout"))
            if self.settings.contains("split"):
                self.splitter.restoreState(self.settings.value("split"))
        self.refresh()

    # ---- barra de título integrada ----

    def _install_title_bar(self):
        """Windows e Linux: uma faixa só no topo, com marca, menus e botões da janela.

        No macOS os menus vão para a barra global do sistema, então a moldura nativa fica.
        """
        self.frameless = sys.platform != "darwin"
        self.native_border = False  # Windows 11 desenha a borda e arredonda os cantos
        if not self.frameless:
            self.title_bar = None
            self.setMenuBar(self.editor_menu)
            return
        self.setWindowFlag(Qt.WindowType.FramelessWindowHint, True)
        self.title_bar = TitleBar(self.editor_menu, light=self.light, parent=self)
        self.title_bar.themeToggleRequested.connect(lambda: self.set_theme(not self.light))
        self.title_bar.panelsToggleRequested.connect(self.toggle_dock)
        self.setMenuWidget(self.title_bar)
        self.resizer = FramelessResizer(self)
        self._sync_frame()

    def _sync_frame(self):
        """Sem borda do sistema, a janela desenha 1 px de borda (e nenhuma quando maximizada)."""
        if not self.frameless:
            return
        margin = 0 if self.native_border or self.isMaximized() or self.isFullScreen() else 1
        self.setContentsMargins(margin, margin, margin, margin)
        if self.title_bar:
            self.title_bar.sync_window_state()
        self.update()

    def paintEvent(self, event):
        super().paintEvent(event)
        if self.frameless and self.contentsMargins().left():
            painter = QPainter(self)
            painter.setPen(QColor(tokens(self.light).control_border))
            painter.drawRect(self.rect().adjusted(0, 0, -1, -1))

    def changeEvent(self, event):
        super().changeEvent(event)
        if event.type() == QEvent.Type.WindowStateChange:
            self._sync_frame()

    def _save_custom_swatches(self, colors):
        if self.restore:
            self.settings.setValue("swatches", colors)

    def _expose_workspace_widgets(self):
        """Preserve public widget access used by integration tests and app extensions.

        New code should prefer workspace/studio. These are references, not duplicate
        owners or duplicate state.
        """
        self.tabs = self.workspace.tabs
        self.stack = self.workspace.stack
        self.canvas = self.workspace.canvas
        self.welcome = self.workspace.welcome
        self.toolbox = self.workspace.tool_palette
        self.dock = self.studio
        self._studio_wanted = True  # escolha do usuário; a tela inicial esconde o painel sozinha
        for name in (
            "splitter",
            "color_panel",
            "layers_page",
            "blend",
            "opacity",
            "lock",
            "layers",
            "history",
            "layer_actions",
        ):
            setattr(self, name, getattr(self.studio, name))
        self.zoom = self.document_status.zoom
        self.dimensions = self.document_status.dimensions

    def add_action(
        self, menu, key, label, callback, *, shortcut=None, enabled=None, separator=False
    ):
        """Registra uma ação da interface sem mexer no despachante de comandos.

        `menu` é o caminho do menu ("Camada" ou "Camada/Máscara de camada");
        `enabled` recebe o estado do motor e diz se a ação vale agora.
        Exemplo: add_action('Camada', 'layer.transform', 'Transformar camada…', callback,
                            shortcut='Ctrl+T', enabled=lambda state: 'doc' in state)
        """
        action = self.registry.register(
            key, label, callback, shortcut=shortcut, enabled=enabled
        )
        self.editor_menu.add_registered_action(menu, action, separator=separator)
        self.registry.sync(self.data)
        return action

    def set_setting(self, key, value):
        self.engine.call("setting", key, value)
        self.refresh()

    def update_options(self):
        self.options.sync(self.data, self.light)

    def set_theme(self, light):
        self.light = light
        theme(QApplication.instance(), light)
        self.canvas.light = light
        self.studio.light = light
        refresh_icons(self, light)
        self.workspace.set_light(light)
        self.options.invalidate()
        self.studio.invalidate()
        if self.title_bar:
            self.title_bar.set_light(light)
        self.refresh()
        self.native_title_theme()
        self.caption_theme.retheme()

    def _thumbnail(self, index):
        """Copy the native scratch buffer before the next native thumbnail call."""
        buffer = self.engine.thumbnail_bytes(index)
        if buffer is None:
            return QPixmap()
        image = QImage(buffer, THUMB_SIZE, THUMB_SIZE, THUMB_SIZE * 4, QImage.Format.Format_RGBA8888).copy()
        # xadrez atrás da miniatura: texto branco ou áreas transparentes continuam visíveis
        pixmap = QPixmap(48, 48)
        painter = QPainter(pixmap)
        painter.fillRect(0, 0, 48, 48, checker_brush(self.light, SPACE.x2 - 2))
        painter.drawImage(0, 0, image)
        painter.end()
        return pixmap

    def select_layer_index(self, index):
        if not self.refreshing:
            self.engine.call("layer", index, 0, 0, None)
            self.refresh()

    def pick_layer_index(self, index, how):
        """Ctrl/Shift+clique no painel Camadas: a escolha fica no motor (fora do histórico)."""
        if not self.refreshing:
            self.engine.call("layer", index, how, 0, None)
            self.refresh()

    def set_layer_visibility(self, index, visible):
        if not self.refreshing:
            self.engine.call("layer", index, 1, visible, None)
            self.refresh()

    def rename_layer_at(self, index, current_name):
        name, ok = QInputDialog.getText(
            self, tr("Renomear camada"), tr("Nome:"), text=current_name
        )
        if ok and name.strip():
            self.engine.call("layer", index, 5, 0, name.strip())
            self.refresh()

    def refresh(self):
        if not self._ready:
            return
        if self.refreshing:
            # Um sync pode redimensionar a área de desenho (ex.: mostrar o painel no
            # primeiro documento) e o viewport recentra o documento no motor; o
            # estado lido no começo deste refresh fica defasado. Em vez de descartar
            # o pedido, refaz o refresh com o estado novo ao terminar o atual.
            self._refresh_pending = True
            return
        self.refreshing = True
        try:
            while True:
                self._refresh_pending = False
                self.data = self.engine.state()
                sessions = self.data["sessions"]
                name = tr_name(sessions[self.data["active"]]["name"]) if sessions else ""
                self.setWindowTitle((name + " - " if name else "") + APP_NAME)
                if self.title_bar:
                    dirty = bool(sessions) and sessions[self.data["active"]]["dirty"]
                    self.title_bar.set_title(name + (" •" if dirty else ""))
                self.registry.sync(self.data)
                self.update_options()
                self.studio.sync(self.data, self._thumbnail)
                self.document_status.sync(self.data)
                self.workspace.sync(self.data)
                # Sem documento a janela mostra só a tela inicial, como no design:
                # barra de opções e painéis voltam quando há o que editar.
                editing = bool(self.data.get("doc"))
                self.options.setVisible(editing)
                self.dock.setVisible(editing and self._studio_wanted)
                self.stateRefreshed.emit(self.data)
                if not self._refresh_pending:
                    break
        finally:
            self.refreshing = False
        event = self.engine.call("dialog")
        if event == DIALOG_EFFECT:
            self.engine.call("modal", 1)
            try:
                effect_dialog(self, self.engine, self.data)
            finally:
                self.engine.call("modal", 0)
            self.refresh()
        elif event == DIALOG_MESSAGE:
            QMessageBox.warning(self, APP_NAME, tr_message(
                self.data["message"], self.data.get("message_format"), self.data.get("message_args") or []))

    def resizeEvent(self, event):
        super().resizeEvent(event)
        if hasattr(self, "studio"):
            compact = self.width() < 1000
            if (
                compact != getattr(self, "compact", None)
                and not self.studio.isFloating()
            ):
                self.compact = compact
                self.resizeDocks(
                    [self.studio],
                    [METRICS.panel - SPACE.x12 if compact else METRICS.panel],
                    Qt.Orientation.Horizontal,
                )

    def native_title_theme(self):
        """Moldura do sistema: tema escuro/claro (com moldura) ou cantos e borda (sem)."""
        if sys.platform != "win32" or QApplication.platformName() != "windows" or not self.isVisible():
            return
        if self.frameless:
            self.native_border = polish_native_frame(self, tokens(self.light).control_border)
            self._sync_frame()
            return
        dark = C.c_int(not self.light)
        C.windll.dwmapi.DwmSetWindowAttribute(C.c_void_p(int(self.winId())), 20, C.byref(dark), C.sizeof(dark))

    def showEvent(self, event):
        super().showEvent(event)
        self.native_title_theme()

    def reset_workspace(self):
        self.dock.setFloating(False)
        self.addDockWidget(Qt.DockWidgetArea.RightDockWidgetArea, self.dock)
        self._studio_wanted = True
        self.dock.show()
        self.resizeDocks([self.dock], [METRICS.panel], Qt.Orientation.Horizontal)
        self.splitter.setSizes(STUDIO_SPLIT)

    def toggle_dock(self):
        self._studio_wanted = not self.dock.isVisible()
        self.dock.setVisible(self._studio_wanted)

    def choose_tool(self, i):
        self.engine.call("tool", i)
        self.refresh()
        self.canvas.setFocus()

    def native_key(self, key):
        self.engine.call("key", key, 0)
        self.refresh()

    def choose_foreground(self):
        self._choose_color(0, "fg", tr("Cor de frente"))

    def choose_background(self):
        self._choose_color(1, "bg", tr("Cor de fundo"))

    def _choose_color(self, target, key, title):
        from PySide6.QtWidgets import QColorDialog

        c = QColorDialog.getColor(QColor(*self.data[key]), self, title)
        if c.isValid():
            self.color_changed(target, c)

    def color_changed(self, target, color):
        self.engine.call("color", target, color.red(), color.green(), color.blue())
        self.refresh()

    def activate(self, index):
        if not self.refreshing and index >= 0:
            self.engine.call("activate", index)
            self.refresh()

    def layer_change(self, op, value):
        if not self.refreshing and "doc" in self.data:
            self.engine.call("layer", self.data["doc"]["active"], op, value, None)
            self.refresh()

    def goto_history(self, row):
        if not self.refreshing and row >= 0:
            self.engine.call("history", row)
            self.refresh()

    def set_history_source(self, row):
        """Estado de origem do Pincel do histórico (especificacao/19)."""
        if row >= 0 and self.engine.call("history_source", row):
            self.refresh()

    def _recent_sizes(self):
        """Tamanhos criados por último (largura, altura, ppi), para a categoria Recentes."""
        if not hasattr(self, "_new_sizes"):
            stored = self.settings.value("new_sizes", [], type=list) if self.restore else []
            self._new_sizes = []
            for item in stored:
                try:
                    w, h, ppi = (int(part) for part in str(item).split(","))
                except ValueError:
                    continue
                if 0 < w <= MAX_DIMENSION and 0 < h <= MAX_DIMENSION and 0 < ppi <= 10000:
                    self._new_sizes.append((w, h, ppi))
        return self._new_sizes

    def new_document(self, w=1920, h=1080):
        spec = new_document_dialog(self, width=w, height=h, recent=self._recent_sizes(),
                                   background=tuple(self.data["bg"][:3]), light=self.light)
        if not spec:
            return False
        r, g, b, a = spec["background"]
        created = bool(self.engine.call("new_document", spec["width"], spec["height"], r, g, b, a,
                                        float(spec["ppi"]), spec["name"]))
        if created:
            size = (spec["width"], spec["height"], spec["ppi"])
            sizes = [size] + [item for item in self._recent_sizes() if item != size]
            self._new_sizes = sizes[:8]
            if self.restore:
                self.settings.setValue("new_sizes", [f"{w},{h},{p}" for w, h, p in self._new_sizes])
        self.refresh()
        return created

    def export_document(self):
        """Exportar: opções no diálogo do design, depois o caminho com a extensão do formato."""
        document = self.data.get("doc")
        if not document or not self.data["sessions"]:
            return False
        session = self.data["sessions"][self.data["active"]]
        options = export_dialog(self, self.engine, document,
                                quality=self.data.get("export", {}).get("jpeg_quality", 90), light=self.light)
        if not options:
            return False
        label, extensions = EXPORT_FORMATS[options["format"]]
        folder = Path(session["path"]).parent if session["path"] else Path()
        suggested = folder / Path(session["name"]).with_suffix("." + extensions[0]).name
        path, _ = QFileDialog.getSaveFileName(
            self, tr("Exportar imagem"), str(suggested), f"{label} (" + " ".join("*." + e for e in extensions) + ")"
        )
        if not path:
            return False
        if Path(path).suffix.lower().lstrip(".") not in extensions:
            path += "." + extensions[0]
        ok = self.engine.export(path, options)
        self.refresh()
        return ok

    def open_files(self, paths=None):
        if paths is None:
            paths, _ = QFileDialog.getOpenFileNames(
                self,
                tr("Abrir imagem"),
                "",
                "Imagens e projetos (*.opx *.apx *.phx *.png *.jpg *.jpeg *.bmp *.tga *.gif *.psd *.psb *.hdr *.tif *.tiff "
                "*.pcx *.wbmp *.pbm *.pgm *.ppm *.pnm *.pam *.pfm *.pic *.pxr *.cin *.dpx);;Todos os arquivos (*)",
            )
        for path in paths:
            if self.engine.call("open", str(path)):
                self.fileOpened.emit(str(path))
        self.refresh()

    def _resolve_transform(self):
        transform = getattr(self.canvas, "transform", None)
        if transform is None or not transform.active:
            return True
        answer = QMessageBox.question(
            self, tr("Transformação em andamento"), tr("Aplicar a transformação antes de continuar?"),
            QMessageBox.StandardButton.Apply | QMessageBox.StandardButton.Discard | QMessageBox.StandardButton.Cancel,
            QMessageBox.StandardButton.Apply,
        )
        if answer == QMessageBox.StandardButton.Cancel:
            return False
        if answer == QMessageBox.StandardButton.Apply:
            transform.commit()
            return not transform.active
        transform.cancel()
        return True

    def save_document(self, save_as=False, export=False):
        if not self._resolve_transform():
            return False
        if not self.data["sessions"]:
            return False
        if export:
            return self.export_document()
        ses = self.data["sessions"][self.data["active"]]
        path = ses["path"]
        if not path or save_as:
            path, _ = QFileDialog.getSaveFileName(
                self, tr("Salvar projeto"), str(Path(ses["name"]).with_suffix(".opx")),
            tr("Projeto {app} (*.opx)").format(app=APP_NAME)
            )
            if not path:
                return False
            if not Path(path).suffix:
                path += ".opx"
        ok = bool(self.engine.call("save", path, 0))
        if ok:
            self.fileSaved.emit(path)
        self.refresh()
        return ok

    def close_document(self, index):
        if not 0 <= index < len(self.data["sessions"]):
            return False
        if index == self.data["active"] and not self._resolve_transform():
            return False
        ses = self.data["sessions"][index]
        if ses["dirty"]:
            answer = QMessageBox.question(
                self,
                tr("Salvar alterações?"),
                tr("Salvar as alterações em “{nome}”?").format(nome=ses["name"]),
                QMessageBox.StandardButton.Save
                | QMessageBox.StandardButton.Discard
                | QMessageBox.StandardButton.Cancel,
                QMessageBox.StandardButton.Save,
            )
            if answer == QMessageBox.StandardButton.Cancel:
                return False
            if answer == QMessageBox.StandardButton.Save:
                self.engine.call("activate", index)
                self.refresh()
                if not self.save_document():
                    return False
        self.engine.call("close", index, 1)
        self.refresh()
        return True

    def run(self, cmd):
        if self.clipboard_controller.handle(cmd):
            return
        if cmd == CMD["NEW"]:
            self.new_document()
            return
        if cmd == CMD["OPEN"]:
            self.open_files()
            return
        if cmd in (CMD["SAVE"], CMD["SAVE_AS"], CMD["EXPORT"]):
            self.save_document(cmd == CMD["SAVE_AS"], cmd == CMD["EXPORT"])
            return
        if cmd == CMD["CLOSE"]:
            self.close_document(self.data["active"])
            return
        if cmd == CMD["QUIT"]:
            self.close()
            return
        if cmd == CMD["TOGGLE_PANELS"]:
            self.toggle_dock()
            return
        if cmd in (CMD["THEME_DARK"], CMD["THEME_LIGHT"]):
            self.set_theme(cmd == CMD["THEME_LIGHT"])
            return
        if cmd in (CMD["IMAGE_SIZE"], CMD["CANVAS_SIZE"]):
            d = self.data.get("doc")
            if d:
                value = size_dialog(self, self.actions[cmd].text(), d["w"], d["h"])
                if value:
                    self.engine.call(
                        "resize", value[0], value[1], cmd == CMD["CANVAS_SIZE"]
                    )
                    self.refresh()
                    if self.recorder is not None:
                        self.recorder.after_resize(cmd == CMD["CANVAS_SIZE"], value[0], value[1])
            return
        if cmd == CMD["ABOUT"]:
            QMessageBox.about(
                self,
                APP_NAME,
                APP_NAME + "\n" + tr("Interface Qt 6 · motor de edição em C") + "\n\n"
                + tr("Pintura, camadas, máscaras, texto, seleção, ajustes e filtros."),
            )
            return
        if cmd == CMD["SHORTCUTS"]:
            text = "\n".join(
                f'{c["key"]}  —  {c["label"]}'
                for c in self.data["commands"]
                if c["key"]
            )
            box = QMessageBox(self)
            box.setWindowTitle(tr("Atalhos"))
            box.setText(
                tr("Ferramentas: V M L W C I B E G S P T U H Z (repita a tecla para alternar no grupo)\n"
                "Espaço: mover a vista · X: trocar cores · D: cores padrão · Ctrl+Shift+P: paleta de comandos")
            )
            box.setDetailedText(text)
            box.exec()
            return
        doc = self.data.get("doc")
        before = (doc["id"], len(doc["history"]), doc["history_index"]) if doc else None
        self.engine.call("command", cmd)
        self.refresh()
        if self.recorder is not None:  # Ações: grava o comando se ele mudou o histórico
            self.recorder.after_command(cmd, before)

    def dragEnterEvent(self, event):
        if event.mimeData().hasUrls():
            event.acceptProposedAction()

    def dropEvent(self, event):
        self.open_files(
            [u.toLocalFile() for u in event.mimeData().urls() if u.isLocalFile()]
        )
        event.acceptProposedAction()

    def closeEvent(self, event):
        if not self._resolve_transform():
            event.ignore()
            return
        for i in reversed(range(len(self.data["sessions"]))):
            if not self.close_document(i):
                event.ignore()
                return
        control = getattr(self, "control", None)
        if control is not None:  # a linha de comando não fala mais com esta janela
            control.stop()
        if self.restore:
            self.settings.setValue("light", self.light)
            self.settings.setValue("geometry", self.saveGeometry())
            self.settings.setValue("layout", self.saveState())
            self.settings.setValue("split", self.splitter.saveState())
        event.accept()
