"""Parameters and read-only previews for basic native editing operations."""

from PySide6.QtCore import QSize, Qt
from PySide6.QtGui import QColor, QImage, QPixmap
from PySide6.QtWidgets import (
    QCheckBox, QColorDialog, QComboBox, QDialog, QDialogButtonBox,
    QFormLayout, QLabel, QPushButton, QSpinBox, QVBoxLayout,
)
from ui.translations import tr


def _buttons(dialog, layout):
    buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel)
    buttons.button(QDialogButtonBox.StandardButton.Ok).setText(tr("Aplicar"))
    buttons.button(QDialogButtonBox.StandardButton.Ok).setObjectName("primary")
    buttons.button(QDialogButtonBox.StandardButton.Cancel).setText(tr("Cancelar"))
    buttons.accepted.connect(dialog.accept)
    buttons.rejected.connect(dialog.reject)
    layout.addWidget(buttons)
    return buttons


class ColorButton(QPushButton):
    def __init__(self, color, parent=None):
        super().__init__(parent)
        self.color = QColor(*color)
        self._update_text()
        self.clicked.connect(self.choose)

    def _update_text(self):
        self.setText(tr("Escolher…  ") + self.color.name().upper())

    def choose(self):
        color = QColorDialog.getColor(self.color, self, tr("Escolher cor"))
        if color.isValid():
            self.color = color
            self._update_text()

    def rgb(self):
        return self.color.red(), self.color.green(), self.color.blue()


class FillDialog(QDialog):
    """Preencher (cor ou padrão da biblioteca) e Contornar seleção (cor).

    `operation()` diz qual chamada do motor recebe `arguments()`."""

    def __init__(self, parent, state, *, stroke=False, pattern_icon=None):
        super().__init__(parent)
        self.stroke = stroke
        self.setWindowTitle(tr("Contornar seleção") if stroke else tr("Preencher"))
        self.setMinimumWidth(320)
        layout = QVBoxLayout(self)
        form = QFormLayout()
        form.setFieldGrowthPolicy(QFormLayout.FieldGrowthPolicy.AllNonFixedFieldsGrow)
        patterns = [] if stroke else state.get("library", {}).get("patterns", [])
        self.content = self.pattern = None
        if patterns:
            self.content = QComboBox()
            self.content.addItems([tr("Cor"), tr("Padrão")])
            form.addRow(tr("Conteúdo"), self.content)
        self.color = ColorButton(state["fg"])
        form.addRow(tr("Cor"), self.color)
        if patterns:
            self.pattern = QComboBox()
            self.pattern.setIconSize(QSize(24, 24))
            for index, name in enumerate(patterns):
                item_icon = pattern_icon(index) if pattern_icon else None
                if item_icon is not None:
                    self.pattern.addItem(item_icon, name)
                else:
                    self.pattern.addItem(name)
            self.pattern.setCurrentIndex(max(0, min(state["settings"].get("pattern", 0), len(patterns) - 1)))
            form.addRow(tr("Padrão"), self.pattern)

            def show_content(index):
                form.setRowVisible(self.color, index == 0)
                form.setRowVisible(self.pattern, index == 1)

            self.content.currentIndexChanged.connect(show_content)
            show_content(0)
        self.opacity = QSpinBox()
        self.opacity.setRange(0, 100)
        self.opacity.setValue(100)
        self.opacity.setSuffix(" %")
        self.blend = QComboBox()
        self.blend.addItems([tr(name) for name in state["blends"]])
        form.addRow(tr("Opacidade"), self.opacity)
        form.addRow(tr("Mesclagem"), self.blend)
        self.preserve = QCheckBox(tr("Preservar transparência"))
        form.addRow(self.preserve)
        if stroke:
            self.width = QSpinBox()
            self.width.setRange(1, 250)
            self.width.setValue(2)
            self.width.setSuffix(" px")
            self.position = QComboBox()
            self.position.addItems(["Dentro", "Centro", "Fora"])
            form.addRow(tr("Largura"), self.width)
            form.addRow(tr("Posição"), self.position)
        layout.addLayout(form)
        _buttons(self, layout)

    def uses_pattern(self):
        return self.content is not None and self.content.currentIndex() == 1

    def operation(self):
        return "stroke" if self.stroke else "fill_pattern" if self.uses_pattern() else "fill"

    def arguments(self):
        tail = (self.opacity.value() / 100, self.blend.currentIndex(), int(self.preserve.isChecked()))
        if self.uses_pattern():
            return (self.pattern.currentIndex(), *tail)
        middle = (self.width.value(), self.position.currentIndex()) if self.stroke else ()
        return (*self.color.rgb(), *middle, *tail)


class TrimDialog(QDialog):
    def __init__(self, parent):
        super().__init__(parent)
        self.setWindowTitle(tr("Aparar imagem"))
        self.setMinimumWidth(320)
        layout = QVBoxLayout(self)
        form = QFormLayout()
        self.basis = QComboBox()
        self.basis.addItems([tr("Pixels transparentes"), tr("Cor do canto superior esquerdo"), tr("Cor do canto inferior direito")])
        form.addRow(tr("Remover"), self.basis)
        layout.addLayout(form)
        self.sides = []
        for label in (tr("Margem superior"), tr("Margem inferior"), tr("Margem esquerda"), tr("Margem direita")):
            check = QCheckBox(label)
            check.setChecked(True)
            self.sides.append(check)
            layout.addWidget(check)
        buttons = _buttons(self, layout)
        for check in self.sides:
            check.toggled.connect(lambda: buttons.button(QDialogButtonBox.StandardButton.Ok).setEnabled(
                any(side.isChecked() for side in self.sides)))

    def arguments(self):
        return self.basis.currentIndex(), sum(1 << i for i, side in enumerate(self.sides) if side.isChecked())


class ColorRangeDialog(QDialog):
    def __init__(self, parent, engine, state):
        super().__init__(parent)
        self.engine = engine
        self.setWindowTitle(tr("Intervalo de cores"))
        self.setMinimumWidth(320)
        layout = QVBoxLayout(self)
        form = QFormLayout()
        self.kind = QComboBox()
        self.kind.addItems([tr("Cor de amostra"), "Realces", "Meios-tons", "Sombras"])
        self.color = ColorButton(state["fg"])
        self.fuzziness = QSpinBox()
        self.fuzziness.setRange(0, 200)
        self.fuzziness.setValue(40)
        self.invert = QCheckBox(tr("Inverter intervalo"))
        form.addRow(tr("Selecionar"), self.kind)
        form.addRow(tr("Amostra"), self.color)
        form.addRow(tr("Tolerância"), self.fuzziness)
        form.addRow(self.invert)
        layout.addLayout(form)
        self.preview = QLabel()
        self.preview.setFixedSize(280, 150)
        self.preview.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.preview.setAccessibleName(tr("Prévia da seleção: branco seleciona; preto exclui"))
        layout.addWidget(self.preview, alignment=Qt.AlignmentFlag.AlignHCenter)
        hint = QLabel(tr("Branco seleciona; preto exclui.\nA seleção atual limita o intervalo."))
        hint.setWordWrap(True)
        layout.addWidget(hint)
        _buttons(self, layout)
        self.kind.currentIndexChanged.connect(self.update_preview)
        self.color.clicked.connect(self.update_preview)
        self.fuzziness.valueChanged.connect(self.update_preview)
        self.invert.toggled.connect(self.update_preview)
        self.update_preview()

    def arguments(self):
        return (self.kind.currentIndex(), *self.color.rgb(), self.fuzziness.value(), int(self.invert.isChecked()))

    def update_preview(self):
        self.color.setEnabled(self.kind.currentIndex() == 0)
        result = self.engine.color_range_preview(
            self.kind.currentIndex(), self.color.rgb(), self.fuzziness.value(), self.invert.isChecked())
        if result:
            mask, width, height = result
            image = QImage(mask, width, height, width, QImage.Format.Format_Grayscale8).copy()
            self.preview.setPixmap(QPixmap.fromImage(image).scaled(
                self.preview.size(), Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.SmoothTransformation))
