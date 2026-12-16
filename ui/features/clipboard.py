"""Exchange owned RGBA copies with Qt's system clipboard."""

from PySide6.QtCore import QObject
from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication
from ui.native import CMD


class ClipboardController(QObject):
    def __init__(self, window):
        super().__init__(window)
        self.window = window
        self.clipboard = QApplication.clipboard()
        self._publishing = False
        self._internal_serial = None
        self.clipboard.dataChanged.connect(self._changed)

    def _changed(self):
        if not self._publishing:
            self._internal_serial = None
        self.window.refresh()

    def sync(self, state):
        mime = self.clipboard.mimeData()
        self.window.actions[CMD["PASTE"]].setEnabled(bool(mime and mime.hasImage()))
        doc = state.get("doc")
        layer = doc["layers"][doc["active"]] if doc else None
        raster = bool(layer and layer["kind"] == 0)
        self.window.actions[CMD["COPY"]].setEnabled(raster)
        self.window.actions[CMD["CUT"]].setEnabled(
            raster and not layer["effective_locked"] and not layer["generated"] and not layer.get("smart")
        )

    def copy(self, *, merged=False, cut=False):
        if not self.window._resolve_transform():
            return
        engine = self.window.engine
        before = engine.state()["clipboard"]["serial"]
        if merged:
            engine.call("copy_merged")
        else:
            engine.call("command", CMD["CUT" if cut else "COPY"])
        serial = engine.state()["clipboard"]["serial"]
        if serial != before:
            result = engine.clipboard_image()
            if result:
                rgba, width, height = result
                image = QImage(rgba, width, height, width * 4, QImage.Format.Format_RGBA8888).copy()
                self._publishing = True
                try:
                    self.clipboard.setImage(image)
                    self._internal_serial = serial
                finally:
                    self._publishing = False
        self.window.refresh()

    def handle(self, command):
        if command in (CMD["COPY"], CMD["CUT"]):
            self.copy(cut=command == CMD["CUT"])
            return True
        if command != CMD["PASTE"]:
            return False
        if not self.window._resolve_transform():
            return True
        image = self.clipboard.image()
        if image.isNull():
            return True
        engine = self.window.engine
        if self._internal_serial != engine.state()["clipboard"]["serial"]:
            image = image.convertToFormat(QImage.Format.Format_RGBA8888)
            if not engine.set_clipboard_image(
                bytes(image.constBits()), image.width(), image.height(), image.bytesPerLine()
            ):
                self.window.refresh()
                return True
        engine.call("command", CMD["PASTE"])
        self.window.refresh()
        return True
