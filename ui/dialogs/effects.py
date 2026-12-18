"""Prévia, confirmação e cancelamento dos efeitos.

Um diálogo só para todos os ajustes e filtros, montado pelo catálogo do motor:
parâmetros (ou a curva) à esquerda e, à direita, OK, Cancelar, Redefinir e a caixa
Visualizar, como no design. Curvas ganha predefinições, canais, Automático e os
campos Entrada/Saída do ponto selecionado. OK grava um estado no histórico;
Cancelar restaura sem histórico.
"""

from PySide6.QtCore import QElapsedTimer, Qt, QTimer
from PySide6.QtWidgets import (
    QButtonGroup,
    QCheckBox,
    QComboBox,
    QDialog,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QPushButton,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.components.effect_controls import param_control
from ui.components.curve_editor import CURVE_PRESETS, CurveEditor, TonalBar, auto_points

CUSTOM_PRESET = "Personalizada"
# Prévia em fatias (qx_effect_step): cada mudança mostra logo os blocos da vista e o resto
# chega em fatias deste tamanho, com a janela respondendo entre elas.
SLICE_MS = 30
# Durante as fatias a tela é atualizada no máximo a cada tanto (e sempre na última).
SLICE_REFRESH_MS = 100


class CurvesPanel(QWidget):
    """Predefinição, canal, gráfico, escala de tons e Entrada/Saída do ponto selecionado."""

    def __init__(self, engine, curves, light, parent=None):
        super().__init__(parent)
        column = QVBoxLayout(self)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(10)
        top = QHBoxLayout()
        top.setSpacing(8)
        self.preset = QComboBox()
        self.preset.setAccessibleName(tr("Predefinição"))
        self.preset.addItems([tr(name) for name, _ in CURVE_PRESETS] + [tr(CUSTOM_PRESET)])
        self.preset.activated.connect(self._preset_picked)
        top.addWidget(self.preset)
        top.addStretch(1)
        segmented = QFrame()
        segmented.setObjectName("segmented")
        row = QHBoxLayout(segmented)
        row.setContentsMargins(2, 2, 2, 2)
        row.setSpacing(2)
        self.channels = QButtonGroup(self)
        for index, (short, name) in enumerate(zip(CurveEditor.SHORT, CurveEditor.CHANNELS)):
            button = QPushButton(short)
            button.setObjectName("segment")
            button.setCheckable(True)
            button.setToolTip(name)
            button.setAccessibleName(tr("Canal {nome}").format(nome=tr(name)))
            button.setMinimumWidth(32)
            self.channels.addButton(button, index)
            row.addWidget(button)
        self.channels.button(0).setChecked(True)
        top.addWidget(segmented)
        column.addLayout(top)

        self.curve = CurveEditor(engine, curves, light)
        self.channels.idClicked.connect(self._channel_picked)
        column.addWidget(self.curve, 1)
        column.addWidget(TonalBar(self.curve))

        fields = QHBoxLayout()
        fields.setSpacing(12)
        self.value_in, self.value_out = QSpinBox(), QSpinBox()
        for text, spin in (("Entrada", self.value_in), (tr("Saída"), self.value_out)):
            spin.setRange(0, 255)
            spin.setFixedWidth(58)
            spin.setKeyboardTracking(False)
            spin.valueChanged.connect(self._fields_edited)
            label = QLabel(text)
            label.setObjectName("fieldLabel")
            label.setBuddy(spin)
            fields.addWidget(label)
            fields.addWidget(spin)
        fields.addStretch(1)
        column.addLayout(fields)
        hint = QLabel(tr("Clique cria um ponto · arraste move · botão direito remove"))
        hint.setObjectName("settingHelp")
        hint.setWordWrap(True)
        column.addWidget(hint)
        self.curve.selectionChanged.connect(self._sync_fields)
        self.curve.changed.connect(self._sync_preset)
        self._syncing = False
        self._sync_fields()
        self._sync_preset()

    def _channel_picked(self, index):
        self.curve.set_channel(index)
        self._sync_preset()

    def _preset_picked(self, index):
        if index < len(CURVE_PRESETS):
            self.curve.set_points(self.curve.channel, CURVE_PRESETS[index][1])

    def _sync_preset(self):
        current = [tuple(round(v, 4) for v in p) for p in self.curve.points[self.curve.channel]]
        for index, (_, points) in enumerate(CURVE_PRESETS):
            if current == [tuple(round(v, 4) for v in p) for p in points]:
                self.preset.setCurrentIndex(index)
                return
        self.preset.setCurrentIndex(len(CURVE_PRESETS))

    def _sync_fields(self):
        point = self.curve.selected_point()
        self._syncing = True
        try:
            for spin, value in zip((self.value_in, self.value_out), point or (0, 0)):
                spin.setEnabled(point is not None)
                spin.setValue(value)
        finally:
            self._syncing = False

    def _fields_edited(self):
        if not self._syncing:
            self.curve.move_selected(self.value_in.value(), self.value_out.value())

    def auto(self):
        """Pontos preto e branco de cada canal de cor; o canal RGB volta ao padrão."""
        histogram = self.curve.histogram or []
        changed = False
        for channel in range(1, min(4, len(histogram))):
            points = auto_points(histogram[channel])
            if points:
                self.curve.set_points(channel, points)
                changed = True
        if changed:
            self.curve.set_points(0, CURVE_PRESETS[0][1])
        self._sync_preset()
        return changed


def effect_dialog(parent, engine, state):
    """Edita o efeito em prévia no motor. OK grava um estado no histórico; Cancelar restaura."""
    current = state["effect"]
    info = engine.effect(current["kind"])
    d = QDialog(parent)
    d.setWindowTitle(info["label"].rstrip(".…"))
    d.setMinimumWidth(560 if info["curves"] else 480)
    outer = QHBoxLayout(d)
    outer.setContentsMargins(18, 16, 18, 16)
    outer.setSpacing(20)
    content = QVBoxLayout()
    content.setSpacing(12)
    outer.addLayout(content, 1)

    # Arrastar um controle gera muitas mudanças: junta as que chegarem em 30 ms numa só prévia.
    pending = {}
    timer = QTimer(d)
    timer.setSingleShot(True)
    timer.setInterval(30)

    slices = QTimer(d)
    slices.setSingleShot(True)
    slices.setInterval(0)
    shown = QElapsedTimer()
    shown.start()

    def next_slice():
        more = engine.call("effect_step", SLICE_MS)
        if more:
            slices.start()
        if not more or shown.elapsed() >= SLICE_REFRESH_MS:
            parent.refresh()
            shown.restart()

    slices.timeout.connect(next_slice)
    engine.call("effect_step", SLICE_MS)  # liga as fatias antes da primeira prévia
    d.preview_slices = slices  # testes

    def flush():
        for key, value in pending.items():
            engine.call("effect_set", key, float(value))
        pending.clear()
        parent.refresh()
        shown.restart()
        slices.start()

    def schedule(key, value):
        pending[key] = value
        if not timer.isActive():
            timer.start()

    timer.timeout.connect(flush)

    setters = {}
    values = dict(current["values"])
    params = list(info["params"])
    pages = []  # (rótulo, controle, lista que manda, valor em que aparece)

    def changed(key, value):
        values[key] = value
        schedule(key, value)
        if any(page[2] == key for page in pages):
            show_pages()

    def show_pages():
        for label, control, key, wanted in pages:
            shown = int(round(values.get(key, 0))) == wanted
            label.setVisible(shown)
            control.setVisible(shown)

    if info.get("layout") == "kernel5" and len(params) >= 25:
        # Personalizado: os 25 primeiros parâmetros são a grade 5 × 5 do núcleo
        kernel = QGridLayout()
        kernel.setHorizontalSpacing(4)
        kernel.setVerticalSpacing(4)
        for index, param in enumerate(params[:25]):
            spin = QSpinBox()
            spin.setRange(int(param["min"]), int(param["max"]))
            spin.setValue(int(values[param["id"]]))
            spin.setAccessibleName(param["label"])
            spin.setFixedWidth(68)
            spin.setAlignment(Qt.AlignmentFlag.AlignCenter)
            spin.valueChanged.connect(lambda value, key=param["id"]: changed(key, value))
            setters[param["id"]] = (lambda v, s=spin: s.setValue(int(v)), param["default"])
            kernel.addWidget(spin, index // 5, index % 5)
        kernel.setColumnStretch(5, 1)
        d.kernel_grid = kernel  # testes
        content.addLayout(kernel)
        params = params[25:]
    if params:
        form = QGridLayout()
        form.setHorizontalSpacing(12)
        form.setVerticalSpacing(10)
        form.setColumnStretch(1, 1)
        for row, param in enumerate(params):
            control, signal, setter = param_control(param, values[param["id"]])
            signal.connect(lambda value, key=param["id"]: changed(key, value))
            setters[param["id"]] = (setter, param["default"])
            label = QLabel(param["label"])
            label.setWordWrap(True)
            label.setMaximumWidth(190)
            label.setBuddy(control)
            form.addWidget(label, row, 0)
            form.addWidget(control, row, 1)
            key, _, wanted = (param.get("when") or "").partition("=")
            if key and wanted.lstrip("-").isdigit():  # página: só aparece quando a lista `key` vale `wanted`
                pages.append((label, control, key, int(wanted)))
        show_pages()
        content.addLayout(form)
    d.param_pages = pages  # testes

    curves = None
    if info["curves"]:
        curves = CurvesPanel(engine, current["curves"], parent.light)
        curves.curve.changed.connect(lambda: None if timer.isActive() else timer.start())
        content.addWidget(curves, 1)
    adjustment = bool(current.get("adjustment"))
    notes = [tr("Camada de ajuste: a prévia é a própria camada") if adjustment else tr("Prévia ao vivo na camada ativa")]
    if info.get("colors"):
        notes.append(tr("usa as cores de frente e de fundo"))
    note = QLabel(" · ".join(notes))
    note.setObjectName("settingHelp")
    note.setWordWrap(True)
    content.addWidget(note)
    content.addStretch(0 if curves else 1)

    # coluna de ações do design
    actions = QVBoxLayout()
    actions.setSpacing(6)
    ok = QPushButton(tr("OK"))
    ok.setObjectName("primary")
    ok.setDefault(True)
    ok.clicked.connect(d.accept)
    cancel = QPushButton(tr("Cancelar"))
    cancel.clicked.connect(d.reject)
    for button in (ok, cancel):
        button.setMinimumWidth(130)
        actions.addWidget(button)
    actions.addSpacing(10)
    if curves:
        auto = QPushButton(tr("Automático"))
        auto.setToolTip(tr("Pontos preto e branco de cada canal pelo histograma (ignora 0,1% em cada ponta)"))
        auto.clicked.connect(curves.auto)
        actions.addWidget(auto)
    reset = QPushButton(tr("Redefinir"))
    reset.setToolTip(tr("Volta aos valores padrão"))

    def restore_defaults():
        for key, (setter, default) in setters.items():
            setter(default)
            values[key] = default
            schedule(key, default)
        show_pages()
        if curves:
            curves.curve.reset()

    reset.clicked.connect(restore_defaults)
    actions.addWidget(reset)
    actions.addStretch(1)
    preview = QCheckBox(tr("Visualizar"))
    preview.setChecked(bool(current.get("preview", True)))
    preview.setVisible(not adjustment)  # na camada de ajuste a prévia não se desliga

    def toggle_preview(enabled):
        engine.call("effect_preview", int(enabled))
        parent.refresh()
        slices.start()

    preview.toggled.connect(toggle_preview)
    actions.addWidget(preview)
    outer.addLayout(actions)
    d.preview_toggle = preview  # testes e automação
    d.curves_panel = curves

    flush()  # mostra a prévia com os valores iniciais
    try:
        commit = d.exec()
    except Exception:
        engine.call("effect_end", 0)
        raise
    timer.stop()
    if commit and pending:
        flush()
    slices.stop()  # confirmar termina os blocos que faltarem; cancelar descarta
    engine.call("effect_end", int(bool(commit)))
    parent.refresh()
    recorder = getattr(parent, "recorder", None)
    if commit and not adjustment and recorder is not None:  # Ações: o efeito confirmado vira um passo
        recorder.after_effect(info, values, curves.curve.points if curves else None)
