"""Preferências no formato do design (busca, categorias à esquerda, linhas de ajuste).

Só apresenta e emite `changed(chave, valor)`; quem aplica e grava é
ui/features/preferences.py. As mudanças valem na hora, como nas configurações
do VS Code: não há botão Aplicar.
"""

import unicodedata

from PySide6.QtCore import QRectF, QSize, Qt, Signal
from PySide6.QtGui import QColor, QPainter, QPixmap
from PySide6.QtWidgets import (
    QButtonGroup,
    QCheckBox,
    QComboBox,
    QDialog,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QPushButton,
    QScrollArea,
    QSpinBox,
    QToolButton,
    QVBoxLayout,
    QWidget,
)

from ui.translations import LANGUAGES, tr
from ui.style import icon
from ui.themes import ACCENTS, tokens

THEME_MODES = (("dark", "Escuro"), ("light", "Claro"), ("system", "Seguir o sistema"))
SNAP_KEYS = (("snap_guides", "Guias"), ("snap_grid", "Grade"), ("snap_bounds", "Limites do documento"))


def fold(text):
    decomposed = unicodedata.normalize("NFD", text)
    return "".join(c for c in decomposed if not unicodedata.combining(c)).casefold()


def theme_preview(mode, ratio=1.0, size=QSize(168, 100)):
    """Miniatura da janela no tema (o modo "system" mostra metade de cada)."""
    pixmap = QPixmap(int(size.width() * ratio), int(size.height() * ratio))
    pixmap.setDevicePixelRatio(ratio)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    w, h = size.width(), size.height()
    dark, light = tokens(False), tokens(True)
    halves = [(dark, 0, w)] if mode == "dark" else [(light, 0, w)] if mode == "light" else \
        [(dark, 0, w // 2), (light, w // 2, w - w // 2)]
    for t, x0, span in halves:
        painter.save()
        painter.setClipRect(x0, 0, span, h)
        painter.fillRect(0, 0, w, h, QColor(t.shell))
        line = QColor(t.border)
        painter.fillRect(0, 9, w, 1, line)
        painter.fillRect(0, 18, w, 1, line)
        painter.fillRect(12, 19, 1, h - 25, line)
        painter.fillRect(13, 19, w - 55, h - 25, QColor(t.canvas))
        painter.fillRect(36, 34, 62, 42, QColor(t.muted))
        painter.fillRect(w - 42, 19, 1, h - 25, line)
        painter.fillRect(w - 34, 28, 28, 4, line)
        painter.fillRect(w - 34, 36, 28, 4, QColor(t.selected))
        painter.fillRect(w - 34, 44, 28, 4, line)
        painter.fillRect(0, h - 6, w, 1, line)
        painter.restore()
    painter.end()
    return pixmap


def accent_dot(color, ratio=1.0, size=22):
    pixmap = QPixmap(int(size * ratio), int(size * ratio))
    pixmap.setDevicePixelRatio(ratio)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    painter.setPen(Qt.PenStyle.NoPen)
    painter.setBrush(QColor(color))
    painter.drawEllipse(QRectF(0, 0, size, size))
    painter.end()
    return pixmap


class SettingRow(QWidget):
    """Uma configuração: "Categoria: Nome" em destaque, ajuda em cinza e o controle."""

    def __init__(self, category, title, help_text, control, parent=None, *, help_args=None):
        super().__init__(parent)
        category, title = tr(category), tr(title)
        # A ajuda chega como chave; o que varia entra depois, para não traduzir
        # uma frase já montada (que não estaria no catálogo).
        help_text = tr(help_text).format(**help_args) if help_args else tr(help_text)
        self.search_text = fold(" ".join((category, title, help_text)))
        column = QVBoxLayout(self)
        column.setContentsMargins(14, 12, 14, 12)
        column.setSpacing(8)
        heading = QLabel(f"{category}: <b>{title}</b>")
        heading.setTextFormat(Qt.TextFormat.RichText)
        column.addWidget(heading)
        if help_text:
            help_label = QLabel(help_text)
            help_label.setObjectName("settingHelp")
            help_label.setWordWrap(True)
            column.addWidget(help_label)
        column.addWidget(control)


class PreferencesDialog(QDialog):
    changed = Signal(str, object)

    def __init__(self, values, *, light=False, parent=None):
        super().__init__(parent)
        self.setWindowTitle(tr("Preferências"))
        self.light = light
        self.values = dict(values)
        self.resize(820, 580)
        self.setMinimumSize(600, 420)
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        outer.setSpacing(0)

        top = QWidget()
        top_column = QVBoxLayout(top)
        top_column.setContentsMargins(28, 16, 28, 12)
        self.search = QLineEdit()
        self.search.setObjectName("settingsSearch")
        self.search.setPlaceholderText(tr("Pesquisar configurações"))
        self.search.setAccessibleName(tr("Pesquisar configurações"))
        self.search.setClearButtonEnabled(True)
        self.search.addAction(icon("search", light), QLineEdit.ActionPosition.LeadingPosition)
        self.search.textChanged.connect(self.filter)
        top_column.addWidget(self.search)
        outer.addWidget(top)
        line = QWidget()
        line.setObjectName("dialogFooter")  # mesma linha divisória
        line.setFixedHeight(1)
        outer.addWidget(line)

        body = QHBoxLayout()
        body.setSpacing(0)
        outer.addLayout(body, 1)
        nav = QWidget()
        nav.setFixedWidth(200)
        nav_column = QVBoxLayout(nav)
        nav_column.setContentsMargins(8, 12, 8, 12)
        nav_column.setSpacing(1)
        self.nav = QButtonGroup(self)
        body.addWidget(nav)
        self.scroll = QScrollArea()
        self.scroll.setWidgetResizable(True)
        self.scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        self.scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        page = QWidget()
        self.page = QVBoxLayout(page)
        self.page.setContentsMargins(14, 4, 28, 32)
        self.page.setSpacing(0)
        self.scroll.setWidget(page)
        body.addWidget(self.scroll, 1)

        self.sections = []  # (título, rótulo, linhas)
        self._build_interface()
        self._build_canvas()
        self._build_files()
        self._build_automation()
        self.empty = QLabel(tr("Nenhuma configuração encontrada."))
        self.empty.setObjectName("settingHelp")
        self.empty.setContentsMargins(14, 18, 14, 0)
        self.empty.hide()
        self.page.addWidget(self.empty)
        self.page.addStretch(1)
        for title, heading, _ in self.sections:
            button = QPushButton(tr(title))
            button.setObjectName("navItem")
            button.setCheckable(True)
            button.clicked.connect(lambda checked=False, h=heading: self.scroll.ensureWidgetVisible(h, 0, 0))
            self.nav.addButton(button)
            nav_column.addWidget(button)
        self.nav.buttons()[0].setChecked(True)
        nav_column.addStretch(1)

        footer = QWidget()
        footer.setObjectName("dialogFooter")
        row = QHBoxLayout(footer)
        row.setContentsMargins(16, 12, 16, 12)  # .dlg-foot do design
        note = QLabel(tr("As mudanças valem na hora."))
        note.setObjectName("settingHelp")
        row.addWidget(note)
        row.addStretch(1)
        close = QPushButton(tr("Fechar"))
        close.setDefault(True)
        close.clicked.connect(self.accept)
        row.addWidget(close)
        outer.addWidget(footer)

    # ---- seções ----

    def _section(self, title, rows):
        heading = QLabel(tr(title))
        heading.setObjectName("prefsHeading")
        heading.setContentsMargins(14, 18, 14, 2)
        self.page.addWidget(heading)
        for row in rows:
            self.page.addWidget(row)
        self.sections.append((title, heading, rows))

    def _build_interface(self):
        themes = QWidget()
        row = QHBoxLayout(themes)
        row.setContentsMargins(0, 2, 0, 0)
        row.setSpacing(12)
        self.theme_group = QButtonGroup(self)
        ratio = self.devicePixelRatioF() or 1.0
        for key, label in THEME_MODES:
            card = QToolButton()
            card.setObjectName("themeCard")
            card.setCheckable(True)
            card.setToolButtonStyle(Qt.ToolButtonStyle.ToolButtonTextUnderIcon)
            card.setIcon(theme_preview(key, ratio, QSize(140, 84)))
            card.setIconSize(QSize(140, 84))
            card.setText(tr(label))
            card.setAccessibleName(tr("Tema {nome}").format(nome=tr(label)))
            card.setProperty("mode", key)
            card.setChecked(key == self.values.get("theme_mode"))
            self.theme_group.addButton(card)
            row.addWidget(card)
        row.addStretch(1)
        self.theme_group.buttonClicked.connect(lambda b: self.changed.emit("theme_mode", b.property("mode")))

        accents = QWidget()
        row = QHBoxLayout(accents)
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(8)
        self.accent_group = QButtonGroup(self)
        for key, (name, base, *_rest) in ACCENTS.items():
            dot = QToolButton()
            dot.setObjectName("accentDot")
            dot.setCheckable(True)
            dot.setFixedSize(30, 30)
            dot.setIcon(accent_dot(base, ratio))
            dot.setIconSize(QSize(22, 22))
            dot.setToolTip(tr(name))
            dot.setAccessibleName(tr("Cor de destaque {nome}").format(nome=tr(name)))
            dot.setProperty("accent", key)
            dot.setChecked(key == self.values.get("accent"))
            self.accent_group.addButton(dot)
            row.addWidget(dot)
        row.addStretch(1)
        self.accent_group.buttonClicked.connect(lambda b: self.changed.emit("accent", b.property("accent")))
        language = QComboBox()
        language.setFixedWidth(220)
        for code, name, _qt in LANGUAGES:
            language.addItem(name, code)
        current = self.values.get("language", LANGUAGES[0][0])
        language.setCurrentIndex(max(0, language.findData(current)))
        language.currentIndexChanged.connect(
            lambda _i: self.changed.emit("language", language.currentData()))
        self.language = language
        language_box = QWidget()
        row = QHBoxLayout(language_box)
        row.setContentsMargins(0, 0, 0, 0)
        row.addWidget(language)
        row.addStretch(1)
        self._section("Interface", [
            SettingRow("Interface", "Idioma",
                       "Menus, painéis e diálogos. A janela aberta continua como está; "
                       "o idioma novo vale ao abrir o programa de novo.", language_box),
            SettingRow("Interface", "Tema de cor", "Define a aparência de painéis, menus e diálogos.", themes),
            SettingRow("Interface", "Cor de destaque",
                       "Usada com moderação: aba ativa, ferramenta ativa e botões principais. "
                       "A marca do OpenPix Studio continua vermelha.", accents),
        ])

    def _check(self, key, label):
        box = QCheckBox(tr(label))
        box.setChecked(bool(self.values.get(key)))
        box.toggled.connect(lambda value: self.changed.emit(key, bool(value)))
        return box

    def _build_canvas(self):
        self.snap = self._check("snap", "Encaixar ferramentas, guias e seleções")
        targets = QWidget()
        column = QVBoxLayout(targets)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(6)
        self.snap_targets = {}
        for key, label in SNAP_KEYS:
            box = self._check(key, label)
            self.snap_targets[key] = box
            column.addWidget(box)
        self.snap.toggled.connect(lambda on: [box.setEnabled(on) for box in self.snap_targets.values()])
        for box in self.snap_targets.values():
            box.setEnabled(self.snap.isChecked())
        self._section("Tela", [
            SettingRow("Tela", "Encaixe", "Pontos perto de uma linha (até 8 px de tela) se prendem a ela.", self.snap),
            SettingRow("Tela", "Encaixar em", "A grade só atrai quando está à mostra (Exibir → Grade).", targets),
        ])

    def _build_files(self):
        quality = QSpinBox()
        quality.setRange(1, 100)
        quality.setSuffix(" %")
        quality.setFixedWidth(90)
        quality.setValue(int(self.values.get("jpeg_quality", 90)))
        quality.setKeyboardTracking(False)
        quality.setAccessibleName(tr("Qualidade JPEG padrão"))
        quality.valueChanged.connect(lambda value: self.changed.emit("jpeg_quality", int(value)))
        self.quality = quality
        quality_box = QWidget()
        row = QHBoxLayout(quality_box)
        row.setContentsMargins(0, 0, 0, 0)
        row.addWidget(quality)
        row.addStretch(1)
        recent = QWidget()
        row = QHBoxLayout(recent)
        row.setContentsMargins(0, 0, 0, 0)
        self.clear_recent = QPushButton(tr("Limpar lista"))
        count = int(self.values.get("recent_count", 0))
        self.clear_recent.setEnabled(count > 0)
        self.clear_recent.clicked.connect(self._clear_recent)
        row.addWidget(self.clear_recent)
        row.addStretch(1)
        autosave = QSpinBox()
        autosave.setRange(0, 60)
        autosave.setSpecialValueText(tr("Desligado"))
        autosave.setSuffix(" min")
        autosave.setFixedWidth(110)
        autosave.setValue(int(self.values.get("autosave_minutes", 2)))
        autosave.setKeyboardTracking(False)
        autosave.setAccessibleName(tr("Intervalo das cópias para recuperação"))
        autosave.valueChanged.connect(lambda value: self.changed.emit("autosave_minutes", int(value)))
        self.autosave = autosave
        autosave_box = QWidget()
        row = QHBoxLayout(autosave_box)
        row.setContentsMargins(0, 0, 0, 0)
        row.addWidget(autosave)
        row.addStretch(1)
        rows = [
            SettingRow("Arquivos", "Qualidade JPEG padrão", "Valor inicial do diálogo Exportar.", quality_box),
            SettingRow("Arquivos", "Cópias para recuperação",
                       "Documentos alterados são copiados nesse intervalo; depois de uma queda, o OpenPix Studio "
                       "oferece recuperá-los ao abrir.", autosave_box),
            SettingRow("Arquivos", "Arquivos recentes",
                       "{n} arquivo em Arquivo → Abrir recentes e na tela inicial." if count == 1
                       else "{n} arquivos em Arquivo → Abrir recentes e na tela inicial.",
                       recent, help_args={"n": count}),
        ]
        self._section("Arquivos", rows)

    def _build_automation(self):
        self.control = self._check("control", "Permitir que a linha de comando controle esta janela")
        self._section("Automação", [
            SettingRow("Automação", "Controle pela linha de comando",
                       "openpixstudio-cli --bridge (run, serve, mcp) passa a editar o documento aberto aqui, "
                       "inclusive por agentes de IA. Só aceita conexões deste computador com a senha "
                       "gravada na sua pasta de usuário.", self.control),
        ])

    def _clear_recent(self):
        self.changed.emit("clear_recent", True)
        self.clear_recent.setEnabled(False)

    # ---- busca ----

    def filter(self, text):
        needle = fold(text.strip())
        any_visible = False
        for _, heading, rows in self.sections:
            shown = 0
            for row in rows:
                visible = not needle or needle in row.search_text
                row.setVisible(visible)
                shown += visible
            heading.setVisible(shown > 0)
            any_visible = any_visible or shown > 0
        self.empty.setVisible(not any_visible)

