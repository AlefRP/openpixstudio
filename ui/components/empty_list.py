"""Accessible empty-state copy that does not consume space reserved for list rows."""

from PySide6.QtCore import Qt
from PySide6.QtWidgets import QListWidget, QLabel


class EmptyStateList(QListWidget):
    def __init__(self, message, parent=None):
        super().__init__(parent)
        self.empty_label = QLabel(message, self.viewport())
        self.empty_label.setObjectName("muted")
        self.empty_label.setWordWrap(True)
        self.empty_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.empty_label.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)

    def sync_empty_state(self):
        self.empty_label.setVisible(self.count() == 0)
        self.empty_label.setGeometry(self.viewport().rect().adjusted(12, 4, -12, -4))

    def resizeEvent(self, event):
        super().resizeEvent(event)
        if hasattr(self, "empty_label"):
            self.sync_empty_state()
