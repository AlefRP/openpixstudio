"""Shared presentation helpers; no native engine calls belong here."""

from PySide6.QtCore import QSize
from PySide6.QtWidgets import QToolButton, QAbstractButton
from ui.style import icon
from ui.themes import METRICS


def tool_button(name, tooltip, callback=None, *, light=False, quiet=False, size=None, parent=None):
    """Botão de ícone do design: 28 px com ícone Lucide de 16 px (METRICS).

    quiet=True: ícone apagado em repouso, cor do texto sob o mouse e no destaque
    quando marcado. `size` troca o tamanho do ícone (os botões dentro de um painel
    usam o ícone pequeno).
    """
    button = QToolButton(parent)
    button.setIcon(icon(name, light, quiet))
    button.setProperty("iconName", name)
    button.setProperty("iconQuiet", quiet)
    button.setToolTip(tooltip)
    button.setIconSize(QSize(size or METRICS.icon, size or METRICS.icon))
    if callback is not None:
        button.clicked.connect(callback)
    return button


def refresh_icons(widget, light):
    """Repinta os ícones na cor do tema. Botões ligados a uma ação usam o ícone da ação."""
    for button in widget.findChildren(QAbstractButton):
        action = button.defaultAction() if isinstance(button, QToolButton) else None
        if action is not None and action.property("iconName"):
            action.setIcon(icon(action.property("iconName"), light, bool(action.property("iconQuiet"))))
            continue
        name = button.property("iconName")
        if name:
            button.setIcon(icon(name, light, bool(button.property("iconQuiet"))))
