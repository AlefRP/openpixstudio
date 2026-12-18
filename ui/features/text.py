"""Camada de texto reeditável, escrita na própria tela (especificacao/27).

O Qt desenha o texto (fontes instaladas, acentos, várias linhas) numa imagem
RGBA; o motor guarda os pixels numa camada junto com os dados abaixo, para que o
texto possa ser aberto e alterado depois. Enquanto for camada de texto, pintura e
filtros são recusados: use Camada → Rasterizar camada de texto.

Modo Texto (T): clicar na tela abre um campo de edição ali; clicar num texto
existente o edita no lugar (a tela mostra a composição sem ele enquanto isso).
Ctrl+Enter, Aplicar ou um clique fora gravam um estado; Esc descarta.
"""

import math

from PySide6.QtCore import QEvent, QObject, Qt
from PySide6.QtGui import QColor, QFont, QFontMetricsF, QImage, QTextOption
from PySide6.QtWidgets import (
    QColorDialog,
    QComboBox,
    QDialog,
    QDialogButtonBox,
    QFontComboBox,
    QFormLayout,
    QFrame,
    QHBoxLayout,
    QLabel,
    QPlainTextEdit,
    QPushButton,
    QSpinBox,
    QToolButton,
    QVBoxLayout,
)

from ui.translations import tr
from ui.components.text_render import (  # noqa: F401  (render_text é API desta feature)
    ALIGNMENTS, DEFAULTS, PADDING, render_text, text_font, text_layer_name,
)
from ui.themes import METRICS, tokens


def text_dialog(window, spec):
    """Edita os dados do texto. Devolve o novo dicionário ou None se cancelado."""
    spec = {**DEFAULTS, **spec}
    d = QDialog(window)
    d.setWindowTitle(tr("Texto"))
    d.setMinimumSize(460, 360)
    layout = QVBoxLayout(d)
    editor = QPlainTextEdit(spec["text"])
    editor.setPlaceholderText(tr("Digite o texto…"))
    layout.addWidget(editor, 1)

    form = QFormLayout()
    family = QFontComboBox()
    family.setCurrentFont(QFont(spec["family"]))
    size = QSpinBox()
    size.setRange(4, 2000)
    size.setValue(int(spec["size"]))
    size.setSuffix(" px")
    row = QHBoxLayout()
    bold, italic = QToolButton(), QToolButton()
    for button, label, key in ((bold, "N", "bold"), (italic, "I", "italic")):
        button.setText(label)
        button.setObjectName("chipToggle")  # sem isto a regra geral de QPushButton impõe 30 px
        button.setCheckable(True)
        button.setChecked(bool(spec[key]))
        button.setFixedSize(METRICS.icon_button + 2, METRICS.segment + 2)
        row.addWidget(button)
    bold.setToolTip(tr("Negrito"))
    italic.setToolTip(tr("Itálico"))
    align = QComboBox()
    align.addItems([tr("À esquerda"), "Centralizado", tr("À direita")])
    align.setCurrentIndex(int(spec["align"]))
    row.addWidget(align, 1)
    color = QPushButton()
    color.setFixedSize(64, 26)
    chosen = {"color": QColor(spec["color"])}

    def show_color():
        color.setStyleSheet(f"background:{chosen['color'].name()};")
        color.setToolTip(chosen["color"].name().upper())

    def pick_color():
        picked = QColorDialog.getColor(chosen["color"], d, tr("Cor do texto"))
        if picked.isValid():
            chosen["color"] = picked
            show_color()

    color.clicked.connect(pick_color)
    show_color()
    form.addRow(tr("Fonte"), family)
    form.addRow(tr("Tamanho"), size)
    form.addRow(tr("Estilo"), row)
    form.addRow(tr("Cor"), color)
    layout.addLayout(form)

    buttons = QDialogButtonBox(
        QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel
    )
    buttons.button(QDialogButtonBox.StandardButton.Ok).setObjectName("primary")
    buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
    buttons.accepted.connect(d.accept)
    buttons.rejected.connect(d.reject)
    layout.addWidget(buttons)
    editor.setFocus()
    if not d.exec():
        return None
    return {
        **spec,
        "text": editor.toPlainText(),
        "family": family.currentFont().family(),
        "size": size.value(),
        "bold": bold.isChecked(),
        "italic": italic.isChecked(),
        "color": chosen["color"].name(),
        "align": align.currentIndex(),
    }


def put_text(window, spec, index=-1, position=None):
    """Grava a camada de texto no motor. index < 0 cria; senão substitui a camada."""
    rendered = render_text(spec)
    if rendered is None:
        return False
    rgba, width, height = rendered
    doc = window.data["doc"]
    if position is None:
        position = ((doc["w"] - width) // 2, (doc["h"] - height) // 2)
    name = text_layer_name(spec)
    ok = window.engine.put_text_layer(index, rgba, width, height, position[0], position[1], name, spec)
    window.refresh()
    return ok


def edit_text(window):
    """Abre o texto da camada ativa, se ela for de texto; senão cria uma camada nova."""
    doc = window.data.get("doc")
    if not doc:
        return
    active = doc["active"]
    layer = doc["layers"][active]
    source = window.engine.layer_source(active) if layer["generated"] else None
    if source and source.get("kind") == "text":
        spec = text_dialog(window, source)
        if spec:
            put_text(window, spec, active, (layer["x"], layer["y"]))
        return
    fg = window.data["fg"]
    spec = text_dialog(window, {"color": QColor(*fg).name()})
    if spec:
        put_text(window, spec)


def text_layer_at(window, x, y):
    """Camada de texto visível e desbloqueada sob o ponto (documento), de cima para baixo: (índice, dados)."""
    doc = window.data.get("doc")
    if not doc:
        return None
    for index in range(len(doc["layers"]) - 1, -1, -1):
        layer = doc["layers"][index]
        if (not layer["generated"] or not layer["visible"] or layer.get("effective_locked", layer["locked"])
                or not (layer["x"] <= x < layer["x"] + layer["w"] and layer["y"] <= y < layer["y"] + layer["h"])):
            continue
        source = window.engine.layer_source(index)
        if source and source.get("kind") == "text":
            return index, {**DEFAULTS, **source}
    return None


class CanvasText(QObject):
    """Modo Texto: um campo de edição sobre a tela, na escala da vista, e uma barra com a fonte.

    O documento só muda ao aplicar (um estado). Mudar de documento, de versão (desfazer, outro
    comando) ou de ferramenta encerra o modo sem gravar."""

    def __init__(self, window):
        super().__init__(window)
        self.window, self.canvas, self.engine = window, window.canvas, window.engine
        self.armed = False
        self.session = None  # {"index", "x", "y", "spec", "key"} enquanto um texto está aberto
        self._placing, self._look, self._narrow = False, None, False
        self.style = {key: DEFAULTS[key] for key in ("family", "size", "bold", "italic", "align")}
        self.action = None
        self.editor = QPlainTextEdit(self.canvas)
        self.editor.setObjectName("canvasText")
        self.editor.setFrameStyle(QFrame.Shape.NoFrame)
        self.editor.setLineWrapMode(QPlainTextEdit.LineWrapMode.NoWrap)
        self.editor.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.editor.setVerticalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.editor.document().setDocumentMargin(0)
        self.editor.textChanged.connect(self.place)
        self.editor.installEventFilter(self)
        self.editor.hide()
        self._build_bar()

    # ---- barra ----

    def _build_bar(self):
        self.bar = QFrame(self.canvas)
        self.bar.setObjectName("textBar")
        rows = QVBoxLayout(self.bar)
        rows.setContentsMargins(6, 4, 6, 4)
        rows.setSpacing(4)
        row, self.second_row = QHBoxLayout(), QHBoxLayout()
        rows.addLayout(row)
        rows.addLayout(self.second_row)
        self.first_row = row
        self.hint = QLabel(tr("Clique na tela para escrever · clique num texto para editar"))
        row.addWidget(self.hint)
        self.family = QFontComboBox()
        self.family.setMaximumWidth(170)
        self.family.setToolTip(tr("Fonte"))
        self.size = QSpinBox()
        self.size.setRange(4, 2000)
        self.size.setSuffix(" px")
        self.size.setToolTip(tr("Tamanho"))
        self.bold, self.italic = QToolButton(), QToolButton()
        for button, label, tip in ((self.bold, "N", tr("Negrito")), (self.italic, "I", tr("Itálico"))):
            button.setText(label)
            button.setObjectName("chipToggle")
            button.setCheckable(True)
            button.setToolTip(tip)
            button.setFixedSize(METRICS.small_button + 2, METRICS.segment)
        self.align = QComboBox()
        self.align.addItems(["Esquerda", "Centro", "Direita"])
        self.align.setToolTip(tr("Alinhamento das linhas"))
        self.color = QPushButton()
        self.color.setFixedSize(34, 24)
        self.color.setToolTip(tr("Cor do texto"))
        self.color.clicked.connect(self.pick_color)
        self.apply_button = QPushButton(tr("Aplicar"))
        self.apply_button.setObjectName("primary")
        self.apply_button.setToolTip(tr("Aplicar o texto (Ctrl+Enter)"))
        self.apply_button.clicked.connect(self.commit)
        self.cancel_button = QPushButton(tr("Cancelar"))
        self.cancel_button.setToolTip(tr("Descartar a edição (Esc)"))
        self.cancel_button.clicked.connect(self.cancel)
        for widget in (self.family, self.size, self.bold, self.italic, self.align, self.color,
                       self.apply_button, self.cancel_button):
            row.addWidget(widget)
        self.family.currentFontChanged.connect(lambda font: self._set("family", font.family()))
        self.size.valueChanged.connect(lambda value: self._set("size", value))
        self.bold.toggled.connect(lambda on: self._set("bold", on))
        self.italic.toggled.connect(lambda on: self._set("italic", on))
        self.align.currentIndexChanged.connect(lambda index: self._set("align", index))
        self.chosen = QColor("#000000")
        self.bar.hide()

    def _show_style(self, spec):
        for widget in (self.family, self.size, self.bold, self.italic, self.align):
            widget.blockSignals(True)
        self.family.setCurrentFont(QFont(spec["family"]))
        self.size.setValue(int(spec["size"]))
        self.bold.setChecked(bool(spec["bold"]))
        self.italic.setChecked(bool(spec["italic"]))
        self.align.setCurrentIndex(int(spec["align"]))
        for widget in (self.family, self.size, self.bold, self.italic, self.align):
            widget.blockSignals(False)
        self.chosen = QColor(spec["color"])
        self.color.setStyleSheet(f"background:{self.chosen.name()};")

    def _set(self, key, value):
        self.style[key] = value
        if self.session:
            self.session["spec"][key] = value
            self.place()
            self.editor.setFocus()

    def pick_color(self):
        picked = QColorDialog.getColor(self.chosen, self.window, tr("Cor do texto"))
        if picked.isValid():
            self.chosen = picked
            self.color.setStyleSheet(f"background:{picked.name()};")
            if self.session:
                self.session["spec"]["color"] = picked.name()
                self.place()
                self.editor.setFocus()

    def layout_bar(self):
        if not self.bar.isVisible():
            return
        t = tokens(self.canvas.light)
        self.bar.setStyleSheet(f"QFrame#textBar {{ background: {t.panel}; border: 1px solid {t.control_border};"
                               " border-radius: 4px; }")
        editing = self.session is not None
        self.hint.setVisible(not editing and self.canvas.width() >= 760)
        self.apply_button.setVisible(editing)
        self.cancel_button.setVisible(editing)
        # tela estreita: fonte mais curta e Aplicar/Cancelar numa segunda linha, sem cortar nada
        narrow = self.canvas.width() < 700
        self.family.setMaximumWidth(120 if narrow else 170)
        if narrow != self._narrow:
            self._narrow = narrow
            for button in (self.apply_button, self.cancel_button):
                self.first_row.removeWidget(button)
                self.second_row.removeWidget(button)
            while self.second_row.count():  # o espaçador da linha de baixo
                self.second_row.takeAt(0)
            if narrow:
                self.second_row.addStretch(1)
            for button in (self.apply_button, self.cancel_button):
                (self.second_row if narrow else self.first_row).addWidget(button)
        self.bar.adjustSize()
        self.bar.move(max(22, (self.canvas.width() - self.bar.width()) // 2),
                      max(22, self.canvas.height() - self.bar.height() - 8))
        self.bar.raise_()

    # ---- modo ----

    def toggle(self):
        if self.armed:
            self.disarm()
        else:
            self.arm()

    def arm(self):
        if "doc" not in self.window.data or not self.window._resolve_transform():
            self._check(False)
            return False
        self.armed = True
        self.tool = self.window.data["tool"]
        self._show_style({**self.style, "color": QColor(*self.window.data["fg"]).name()})
        self.canvas.setCursor(Qt.CursorShape.IBeamCursor)
        button = self.window.toolbox.button_for(self.tool)
        if button is not None:
            button.setChecked(False)
        self.bar.show()
        self.layout_bar()
        self._check(True)
        return True

    def disarm(self):
        self.cancel()
        self.armed = False
        self.bar.hide()
        self.canvas.unsetCursor()
        self._check(False)
        if self.window.data.get("doc"):
            self.window.toolbox.sync(self.window.data)  # a ferramenta do motor volta a ficar marcada

    def _check(self, on):
        if self.action is not None:
            self.action.setChecked(on)

    def sync(self, state):
        if self.session and (not state.get("doc") or self._key(state) != self.session["key"]):
            self.cancel()  # outro documento, desfazer ou outro comando: o texto aberto sai sem gravar
        transforming = self.canvas.transform is not None and self.canvas.transform.active
        if self.armed and (not state.get("doc") or state["tool"] != self.tool or transforming):
            self.disarm()
        elif self.session:
            self.place()
        if self.armed:  # a ferramenta do motor fica guardada, mas o destaque é do Texto
            button = self.window.toolbox.button_for(state["tool"])
            if button is not None:
                button.setChecked(False)
        self.layout_bar()

    @staticmethod
    def _key(state):
        doc = state.get("doc")
        return (doc["id"], doc["version"]) if doc else None

    # ---- gestos ----

    def document_point(self, event):
        d = self.canvas.state["doc"]
        return ((event.position().x() - d["x"] - 20) / d["zoom"], (event.position().y() - d["y"] - 20) / d["zoom"])

    def press(self, event):
        if not self.armed or event.button() == Qt.MouseButton.MiddleButton:
            return False
        if event.button() != Qt.MouseButton.LeftButton:
            return True
        if self.session:  # clique fora do campo aplica
            self.commit()
            return True
        x, y = self.document_point(event)
        hit = text_layer_at(self.window, x, y)
        if hit:
            index, spec = hit
            layer = self.window.data["doc"]["layers"][index]
            self.begin(index, layer["x"], layer["y"], spec)
        else:
            spec = {**DEFAULTS, **self.style, "text": "", "color": self.chosen.name()}
            self.begin(-1, math.floor(x) - PADDING, math.floor(y) - PADDING, spec)
        return True

    def move(self, event):
        return self.armed

    def release(self, event):
        return self.armed

    def paint(self, painter):
        pass

    # ---- edição ----

    def begin(self, index, x, y, spec):
        state = self.window.data
        self.session = {"index": index, "x": int(x), "y": int(y), "spec": dict(spec), "key": self._key(state)}
        self._look = None
        self._show_style(spec)
        if index >= 0:  # o texto antigo some da tela enquanto o novo é escrito
            data = self.engine.composite_without(index)
            doc = state["doc"]
            self.canvas.override = (QImage(data, doc["w"], doc["h"], doc["w"] * 4, QImage.Format.Format_RGBA8888).copy()
                                    if data else None)
        self.editor.blockSignals(True)
        self.editor.setPlainText(spec["text"])
        self.editor.blockSignals(False)
        cursor = self.editor.textCursor()
        cursor.movePosition(cursor.MoveOperation.End)
        self.editor.setTextCursor(cursor)
        self.place()
        self.editor.show()
        self.editor.setFocus()
        self.layout_bar()
        self.canvas.update()

    def place(self):
        """Campo na posição e escala da vista: o texto aparece onde a camada vai ficar."""
        if not self.session or not self.canvas.state.get("doc") or self._placing:
            return
        self._placing = True  # mudar fonte e alinhamento do documento do campo avisa textChanged de novo
        try:
            self._place()
        finally:
            self._placing = False

    def _place(self):
        d, spec = self.canvas.state["doc"], self.session["spec"]
        zoom = d["zoom"]
        font = text_font({**spec, "size": max(1, round(spec["size"] * zoom))})
        look = (font.toString(), int(spec["align"]), spec["color"])
        if look != self._look:  # só quando muda: o campo se refaz a cada troca
            self._look = look
            # a folha de estilo do tema define a fonte dos campos: a do texto vai na própria folha
            family = font.family().replace('"', "")
            self.editor.setStyleSheet(
                f'QPlainTextEdit#canvasText {{ background: transparent; color: {spec["color"]}; border: none;'
                f' padding: 0; font-family: "{family}"; font-size: {font.pixelSize()}px;'
                f' font-weight: {"bold" if spec["bold"] else "normal"};'
                f' font-style: {"italic" if spec["italic"] else "normal"}; }}')
            self.editor.setFont(font)
            option = QTextOption(ALIGNMENTS[int(spec["align"])])
            option.setWrapMode(QTextOption.WrapMode.NoWrap)
            self.editor.document().setDefaultTextOption(option)
        metrics = QFontMetricsF(font)
        lines = self.editor.toPlainText().split("\n")
        width = max(metrics.horizontalAdvance(line) for line in lines) + metrics.averageCharWidth() * 2
        height = metrics.lineSpacing() * len(lines) + 4
        left = d["x"] + 20 + (self.session["x"] + PADDING) * zoom
        top = d["y"] + 20 + (self.session["y"] + PADDING) * zoom
        self.editor.setGeometry(round(left), round(top), math.ceil(width) + 2, math.ceil(height))

    def eventFilter(self, watched, event):
        if watched is self.editor and event.type() == QEvent.Type.KeyPress:
            if event.key() == Qt.Key.Key_Escape:
                self.cancel()
                return True
            if (event.key() in (Qt.Key.Key_Return, Qt.Key.Key_Enter)
                    and event.modifiers() & Qt.KeyboardModifier.ControlModifier):
                self.commit()
                return True
        if watched is self.editor and event.type() == QEvent.Type.Wheel:  # zoom da vista, não rolagem do campo
            point = self.editor.mapTo(self.canvas, event.position().toPoint())
            self.engine.call("scroll", point.x() - 20, point.y() - 20, event.angleDelta().y() / 120)
            self.canvas.changed.emit()
            return True
        return super().eventFilter(watched, event)

    def _end(self):
        session, self.session = self.session, None
        self.editor.hide()
        if self.canvas.override is not None:
            self.canvas.override = None
            self.engine.composite_without(-1)
        self.canvas.setFocus()
        self.layout_bar()
        self.canvas.update()
        return session

    def cancel(self):
        if self.session:
            self._end()

    def commit(self):
        if not self.session:
            return False
        text = self.editor.toPlainText()
        session = self._end()
        spec = {**session["spec"], "text": text}
        if self._key(self.engine.state()) != session["key"] or not text.strip():
            self.window.refresh()
            return False  # documento mudou no meio, ou texto vazio: nada a gravar
        ok = put_text(self.window, spec, session["index"], (session["x"], session["y"]))
        if ok:
            self.style.update({key: spec[key] for key in self.style})
        return ok


def install(window):
    text = CanvasText(window)
    window.canvas.text = text
    window.canvas.interactions.append(text)
    action = window.add_action(
        "Camada", "layer.text", "Texto na tela", text.toggle,
        shortcut="T", enabled=lambda state: "doc" in state, separator=True,
    )
    action.setCheckable(True)
    text.action = action
    window.add_action("Camada", "layer.text_dialog", "Texto em janela…", lambda: (text.disarm(), edit_text(window)),
                      enabled=lambda state: "doc" in state)
    window.toolbox.add_action_button(tr("Texto"), "type", shortcut="T", action=action)
    window.stateRefreshed.connect(text.sync)
    window.workspace.tool_palette.toolRequested.connect(lambda _tool: text.disarm())
    window.options.toolRequested.connect(lambda _tool: text.disarm())
