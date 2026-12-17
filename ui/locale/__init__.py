"""Catálogos da interface, indexados pelo texto em português (a língua de origem).

Dados puros: nenhum import de Qt nem do resto da interface. Português não tem
catálogo porque é a chave; `ui/translations.py` usa estes dicionários.
"""

from ui.locale import en, es

CATALOGS = {
    "pt": {},
    "en": en.TEXTS,
    "es": es.TEXTS,
}
