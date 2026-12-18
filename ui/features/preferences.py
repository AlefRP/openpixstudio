"""Editar → Preferências… (Ctrl+K): aplica e grava o que o diálogo emite.

Tema (escuro, claro ou seguir o sistema), cor de destaque, encaixe (as mesmas
ações de Exibir → Encaixar), qualidade JPEG padrão, intervalo das cópias para
recuperação e a lista de recentes. Tudo
fica em QSettings e é reaplicado ao abrir o programa; sem restaurar (testes,
capturas) nada é lido nem gravado.
"""

from PySide6.QtCore import Qt
from PySide6.QtGui import QGuiApplication

from ui.dialogs.preferences import PreferencesDialog
from ui.translations import language
from ui.themes import DEFAULT_ACCENT, current_accent, use_accent

SNAP_ACTIONS = {"snap": "snap.toggle", "snap_guides": "snap.snap_guides", "snap_grid": "snap.snap_grid",
                "snap_bounds": "snap.snap_bounds"}


def system_is_light():
    """Esquema de cores do sistema (Qt 6.5+); sem essa informação, escuro."""
    hints = QGuiApplication.styleHints()
    scheme = getattr(hints, "colorScheme", None)
    return bool(scheme) and scheme() == Qt.ColorScheme.Light


class Preferences:
    def __init__(self, window):
        self.window = window
        self.restore = window.restore
        settings = window.settings
        read = (lambda key, default, kind: settings.value(key, default, type=kind)) if self.restore else \
            (lambda key, default, kind: default)
        self.theme_mode = read("theme_mode", "", str) or ("light" if window.light else "dark")
        use_accent(read("accent", DEFAULT_ACCENT, str))
        quality = read("jpeg_quality", 0, int)
        if 1 <= quality <= 100:
            window.engine.call("setting", "jpeg_quality", float(quality))
        for key, action_key in SNAP_ACTIONS.items():
            if self.restore and settings.contains("snap/" + key):
                window.actions[action_key].setChecked(settings.value("snap/" + key, True, type=bool))
        if self.theme_mode == "system":
            window.light = system_is_light()  # a janela aplica o tema logo depois de instalar os fluxos
        hints = QGuiApplication.styleHints()
        if hasattr(hints, "colorSchemeChanged"):
            hints.colorSchemeChanged.connect(self._system_changed)

    def _save(self, key, value):
        if self.restore:
            self.window.settings.setValue(key, value)

    def _system_changed(self, *_):
        if self.theme_mode == "system" and system_is_light() != self.window.light:
            self.window.set_theme(system_is_light())

    def values(self):
        state = self.window.data
        values = {
            "language": language(),
            "theme_mode": self.theme_mode,
            "accent": current_accent(),
            "jpeg_quality": state.get("export", {}).get("jpeg_quality", 90),
            "recent_count": len(getattr(self.window, "recent_files", [])),
            "autosave_minutes": getattr(getattr(self.window, "recovery", None), "minutes", 0),
            "control": bool(getattr(self.window, "control", None) and self.window.control.enabled),
        }
        for key, action_key in SNAP_ACTIONS.items():
            values[key] = self.window.actions[action_key].isChecked()
        return values

    def apply(self, key, value):
        window = self.window
        if key == "language":
            # Refazer menus, painéis e diálogos de uma janela aberta trocaria
            # widgets sob o pé do usuário; a escolha vale na próxima abertura.
            self._save("language", value)
        elif key == "theme_mode":
            self.theme_mode = value
            self._save("theme_mode", value)
            window.set_theme(system_is_light() if value == "system" else value == "light")
        elif key == "accent":
            self._save("accent", use_accent(value))
            window.set_theme(window.light)
        elif key in SNAP_ACTIONS:
            window.actions[SNAP_ACTIONS[key]].setChecked(bool(value))
            self._save("snap/" + key, bool(value))
        elif key == "jpeg_quality":
            window.engine.call("setting", "jpeg_quality", float(value))
            self._save("jpeg_quality", int(value))
            window.refresh()
        elif key == "autosave_minutes":
            recovery = getattr(window, "recovery", None)
            if recovery is not None:
                recovery.set_interval(int(value))
            self._save("autosave_minutes", int(value))
        elif key == "control":
            control = getattr(window, "control", None)
            if control is not None:
                control.set_enabled(bool(value))
                self._save("control/enabled", control.enabled)
        elif key == "clear_recent":
            recent = getattr(window, "recent_files", None)
            if recent is not None:
                recent.clear()
            self._save("recent", [])
            window.welcome.set_recent([])

    def open(self):
        dialog = PreferencesDialog(self.values(), light=self.window.light, parent=self.window)
        dialog.changed.connect(self.apply)
        self.window.preferences_dialog = dialog  # testes e automação
        dialog.exec()
        self.window.preferences_dialog = None


def install(window):
    preferences = Preferences(window)
    window.preferences = preferences
    window.preferences_dialog = None
    window.add_action("Editar", "edit.preferences", "Preferências…", preferences.open,
                      shortcut="Ctrl+K", separator=True)
