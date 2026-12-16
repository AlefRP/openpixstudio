"""Catálogo de comandos por família: cada módulo devolve os seus em `build(session)`.

A sessão (ui/automation/session.py) junta tudo com `build()` abaixo e recusa id
repetido. Um comando novo entra no módulo da sua família, com id estável, rótulo em
português e parâmetros conferidos por ui/automation/schema.py.
"""

from ui.automation.commands.document import build as _document
from ui.automation.commands.edit import build as _edit
from ui.automation.commands.selection import build as _selection
from ui.automation.commands.layers import build as _layers
from ui.automation.commands.tool import build as _tool
from ui.automation.commands.document_aids import build as _document_aids
from ui.automation.commands.effects import build as _effects


def build(session):
    """Todos os comandos, na ordem das famílias."""
    for family in (_document, _edit, _selection, _layers, _tool, _document_aids, _effects):
        yield from family(session)
