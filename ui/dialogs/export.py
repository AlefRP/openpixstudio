"""Exportar: prévia da composição, formato, qualidade, transparência, profundidade e tamanho.

Só aparecem opções que o motor cumpre (src/io/px_image.c): PNG, JPG, TIFF, BMP,
TGA, PSD, PCX, WBMP, PNM (PPM/PNM/PBM/PGM/PAM/PFM pela extensão), Radiance HDR
(.hdr/.pic), Pixar (.pxr) e Cineon/DPX (.cin/.dpx); qualidade do JPEG;
transparência ou composição sobre branco; 8 ou 16 bits por canal (PNG, TIFF e
PSD); tamanho final com reamostragem. PCX, WBMP, PNM, HDR, Pixar e Cineon/DPX
não guardam alfa: a composição vai sobre branco. O tamanho estimado vem do
próprio codificador (Engine.export_estimate), calculado sobre uma versão
reduzida e atualizado com um pequeno atraso.
"""

from PySide6.QtCore import QMargins, QSize, Qt, QTimer
from PySide6.QtGui import QColor, QImage, QPainter, QPixmap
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
    QSlider,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

from ui.translations import tr
from ui.native import (
    DEPTH16_FORMATS,
    EXPORT_FORMATS,
    FORMAT_CINEON,
    FORMAT_DPX,
    FORMAT_HDR,
    FORMAT_JPEG,
    FORMAT_PCX,
    FORMAT_PIXAR,
    FORMAT_PNG,
    FORMAT_PNM,
    FORMAT_PSD,
    FORMAT_WBMP,
    MAX_DIMENSION,
    RESAMPLE_BICUBIC,
    RESAMPLE_BILINEAR,
    RESAMPLE_NEAREST,
)

SCALES = (("25%", 0.25), ("50%", 0.5), ("100%", 1.0), ("200%", 2.0))
RESAMPLES = (("Bicúbica", RESAMPLE_BICUBIC), ("Bilinear", RESAMPLE_BILINEAR), ("Vizinho mais próximo", RESAMPLE_NEAREST))
DEPTHS = (("8 bits por canal", 8), ("16 bits por canal", 16))
# Formatos sem canal alfa (o JPEG já compõe sobre branco; o PSD fica com as camadas).
OPAQUE_FORMATS = (FORMAT_JPEG, FORMAT_PCX, FORMAT_WBMP, FORMAT_PNM, FORMAT_HDR, FORMAT_PIXAR, FORMAT_CINEON,
                  FORMAT_DPX)
PREVIEW_MAX = QSize(1200, 900)  # a prévia é reduzida uma vez; o resto é desenho
ESTIMATE_DELAY_MS = 250


def file_size_text(size):
    """Bytes em texto curto, com vírgula decimal: "≈ 3,7 MB"."""
    if size < 0:
        return "—"
    for unit, scale in (("GB", 1 << 30), ("MB", 1 << 20), ("KB", 1 << 10)):
        if size >= scale:
            return "≈ " + f"{size / scale:.1f}".replace(".", ",") + " " + unit
    return f"≈ {round(size)} bytes"


def composite_preview(engine):
    """Composição do documento reduzida para a prévia (cópia própria, independe do motor)."""
    copied = engine.composite_bytes()
    if not copied:
        return QImage()
    data, width, height = copied
    image = QImage(data, width, height, width * 4, QImage.Format.Format_RGBA8888)
    if width > PREVIEW_MAX.width() or height > PREVIEW_MAX.height():
        return image.scaled(PREVIEW_MAX, Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.SmoothTransformation)
    return image.copy()  # o QImage acima aponta para `data`, que sai de escopo


class PreviewImage(QWidget):
    """A imagem centralizada, com xadrez onde há transparência ou fundo branco quando não há."""

    def __init__(self, image, parent=None):
        super().__init__(parent)
        self.image = image
        self.transparent = True
        self.setMinimumSize(220, 160)

    def paintEvent(self, event):
        if self.image.isNull():
            return
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        size = self.image.size().scaled(self.size().shrunkBy(QMargins(24, 24, 24, 24)),
                                        Qt.AspectRatioMode.KeepAspectRatio)
        if size.width() > self.image.width():  # não amplia além do tamanho da prévia
            size = self.image.size()
        x, y = (self.width() - size.width()) // 2, (self.height() - size.height()) // 2
        p.fillRect(x - 1, y - 1, size.width() + 2, size.height() + 2, QColor(0, 0, 0, 60))
        if self.transparent:
            cell = 8
            for row in range(0, size.height(), cell):
                for column in range(0, size.width(), cell):
                    tone = Qt.GlobalColor.white if (row // cell + column // cell) % 2 == 0 else Qt.GlobalColor.lightGray
                    p.fillRect(x + column, y + row, min(cell, size.width() - column), min(cell, size.height() - row), tone)
        else:
            p.fillRect(x, y, size.width(), size.height(), Qt.GlobalColor.white)
        p.drawImage(x, y, self.image.scaled(size, Qt.AspectRatioMode.IgnoreAspectRatio,
                                            Qt.TransformationMode.SmoothTransformation))


class ExportDialog(QDialog):
    """Escolha das opções; `options()` vai para Engine.export."""

    def __init__(self, parent, engine, document, *, quality=90, light=False):
        super().__init__(parent)
        self.setWindowTitle(tr("Exportar"))
        self.engine = engine
        self.document = document
        self.light = light
        self.resize(1000, 600)
        self.setMinimumSize(680, 460)
        self.aspect = document["w"] / max(1, document["h"])
        self._syncing = False

        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        outer.setSpacing(0)
        body = QHBoxLayout()
        body.setSpacing(0)
        outer.addLayout(body, 1)
        body.addWidget(self._preview_area(), 1)
        body.addWidget(self._options_panel(quality))
        outer.addWidget(self._footer())

        self.estimate_timer = QTimer(self)
        self.estimate_timer.setSingleShot(True)
        self.estimate_timer.setInterval(ESTIMATE_DELAY_MS)
        self.estimate_timer.timeout.connect(self._estimate)
        self.format_group.button(FORMAT_PNG).setChecked(True)
        self._format_changed()

    # ---- montagem ----

    def _preview_area(self):
        area = QWidget()
        area.setObjectName("previewArea")
        column = QVBoxLayout(area)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(0)
        self.preview = PreviewImage(composite_preview(self.engine))
        column.addWidget(self.preview, 1)
        footer = QWidget()
        footer.setObjectName("previewFooter")
        footer.setFixedHeight(34)
        row = QHBoxLayout(footer)
        row.setContentsMargins(16, 0, 16, 0)
        row.setSpacing(16)
        self.format_note = QLabel()
        self.size_note = QLabel()
        self.dimensions_note = QLabel()
        row.addWidget(self.format_note)
        row.addWidget(self.size_note)
        row.addStretch(1)
        row.addWidget(self.dimensions_note)
        column.addWidget(footer)
        return area

    def _section(self, layout, title):
        label = QLabel(title)
        label.setObjectName("groupTitle")
        layout.addWidget(label)

    def _options_panel(self, quality):
        panel = QWidget()
        panel.setObjectName("sidePanel")
        panel.setFixedWidth(310)
        column = QVBoxLayout(panel)
        column.setContentsMargins(18, 18, 18, 18)
        column.setSpacing(10)

        self._section(column, "FORMATO")
        segmented = QFrame()
        segmented.setObjectName("segmented")
        grid_format = QGridLayout(segmented)
        grid_format.setContentsMargins(2, 2, 2, 2)
        grid_format.setSpacing(2)
        self.format_group = QButtonGroup(self)
        for index, (name, _) in enumerate(EXPORT_FORMATS):
            button = QPushButton(name)
            button.setObjectName("segment")
            button.setCheckable(True)
            button.setMinimumHeight(26)
            self.format_group.addButton(button, index)
            grid_format.addWidget(button, index // 3, index % 3)
        self.format_group.idClicked.connect(lambda _: self._format_changed())
        column.addWidget(segmented)

        self.quality_box = QWidget()
        quality_column = QVBoxLayout(self.quality_box)
        quality_column.setContentsMargins(0, 2, 0, 0)
        quality_column.setSpacing(6)
        header = QHBoxLayout()
        label = QLabel(tr("Qualidade"))
        label.setObjectName("fieldLabel")
        self.quality_value = QLabel()
        header.addWidget(label)
        header.addStretch(1)
        header.addWidget(self.quality_value)
        quality_column.addLayout(header)
        self.quality = QSlider(Qt.Orientation.Horizontal)
        self.quality.setRange(1, 100)
        self.quality.setValue(max(1, min(100, int(quality))))
        self.quality.setAccessibleName(tr("Qualidade do JPEG"))
        self.quality.valueChanged.connect(self._changed)
        label.setBuddy(self.quality)
        quality_column.addWidget(self.quality)
        column.addWidget(self.quality_box)
        self.transparent = QCheckBox(tr("Manter transparência"))
        self.transparent.setChecked(True)
        self.transparent.setToolTip(tr("Desligada, a imagem é composta sobre branco."))
        self.transparent.toggled.connect(self._changed)
        column.addWidget(self.transparent)

        self.depth_box = QWidget()
        depth_row = QHBoxLayout(self.depth_box)
        depth_row.setContentsMargins(0, 2, 0, 0)
        depth_row.setSpacing(10)
        label = QLabel(tr("Profundidade"))
        label.setObjectName("fieldLabel")
        self.depth = QComboBox()
        self.depth.addItems([tr(text) for text, _ in DEPTHS])
        self.depth.setAccessibleName(tr("Bits por canal"))
        self.depth.setToolTip(tr("A edição é em 8 bits por canal. 16 bits gravam cada valor expandido "
                              "(255 vira 65535), para programas e fluxos que esperam arquivos de 16 bits."))
        self.depth.currentIndexChanged.connect(self._changed)
        label.setBuddy(self.depth)
        depth_row.addWidget(label)
        depth_row.addWidget(self.depth, 1)
        column.addWidget(self.depth_box)
        column.addSpacing(10)

        self._section(column, tr("TAMANHO"))
        grid = QGridLayout()
        grid.setHorizontalSpacing(10)
        grid.setVerticalSpacing(10)
        self.width_field, self.height_field = QSpinBox(), QSpinBox()
        for spin, value in ((self.width_field, self.document["w"]), (self.height_field, self.document["h"])):
            spin.setRange(1, MAX_DIMENSION)
            spin.setSuffix(" px")
            spin.setValue(value)
            spin.setKeyboardTracking(False)
        self.width_field.valueChanged.connect(lambda value: self._size_edited(value, None))
        self.height_field.valueChanged.connect(lambda value: self._size_edited(None, value))
        self.scale = QComboBox()
        self.scale.addItems([label for label, _ in SCALES] + ["Personalizada"])
        self.scale.setCurrentIndex(2)
        self.scale.activated.connect(self._scale_picked)
        self.resample = QComboBox()
        self.resample.addItems([tr(label) for label, _ in RESAMPLES])
        self.resample.currentIndexChanged.connect(self._changed)
        for index, (text, widget) in enumerate(((tr("Largura"), self.width_field), (tr("Altura"), self.height_field),
                                                ("Escala", self.scale), ("Reamostragem", self.resample))):
            box = QVBoxLayout()
            box.setSpacing(6)
            label = QLabel(text)
            label.setObjectName("fieldLabel")
            label.setBuddy(widget)
            box.addWidget(label)
            box.addWidget(widget)
            grid.addLayout(box, index // 2, index % 2)
        column.addLayout(grid)
        note = QLabel(tr("A largura e a altura mantêm a proporção do documento."))
        note.setObjectName("settingHelp")
        note.setWordWrap(True)
        column.addWidget(note)
        column.addStretch(1)
        return panel

    def _footer(self):
        footer = QWidget()
        footer.setObjectName("dialogFooter")
        row = QHBoxLayout(footer)
        row.setContentsMargins(16, 12, 16, 12)
        row.addStretch(1)
        cancel = QPushButton(tr("Cancelar"))
        cancel.clicked.connect(self.reject)
        self.export_button = QPushButton(tr("Exportar…"))
        self.export_button.setObjectName("primary")
        self.export_button.setDefault(True)
        self.export_button.clicked.connect(self.accept)
        row.addWidget(cancel)
        row.addWidget(self.export_button)
        return footer

    # ---- estado ----

    def format(self):
        return max(0, self.format_group.checkedId())

    def _format_changed(self):
        jpeg, psd = self.format() == FORMAT_JPEG, self.format() == FORMAT_PSD
        self.quality_box.setVisible(jpeg)
        # PCX, WBMP, PNM, HDR, Pixar e Cineon/DPX não guardam alfa; o PSD guarda as camadas com a transparência
        self.transparent.setVisible(self.format() not in OPAQUE_FORMATS and not psd)
        self.depth_box.setVisible(self.format() in DEPTH16_FORMATS)
        self._changed()

    def _size_edited(self, width, height):
        if self._syncing:
            return
        self._syncing = True
        try:  # proporcional: o outro lado acompanha
            if width is not None:
                self.height_field.setValue(max(1, min(MAX_DIMENSION, round(width / self.aspect))))
            else:
                self.width_field.setValue(max(1, min(MAX_DIMENSION, round(height * self.aspect))))
            factor = self.width_field.value() / self.document["w"]
            match = [i for i, (_, value) in enumerate(SCALES) if abs(value - factor) < 1e-6]
            self.scale.setCurrentIndex(match[0] if match else len(SCALES))
        finally:
            self._syncing = False
        self._changed()

    def _scale_picked(self, index):
        if index >= len(SCALES):
            return
        factor = SCALES[index][1]
        self._syncing = True
        try:
            self.width_field.setValue(max(1, min(MAX_DIMENSION, round(self.document["w"] * factor))))
            self.height_field.setValue(max(1, min(MAX_DIMENSION, round(self.document["h"] * factor))))
        finally:
            self._syncing = False
        self._changed()

    def _changed(self):
        options = self.options()
        jpeg, psd = options["format"] == FORMAT_JPEG, options["format"] == FORMAT_PSD
        self.quality_value.setText(f"{options['quality']}%")
        name = EXPORT_FORMATS[options["format"]][0]
        self.format_note.setText(
            name
            + (tr(" · qualidade {q}%").format(q=options["quality"]) if jpeg
               else tr(" · com camadas") if psd
               else "" if options["transparent"] else tr(" · sobre branco"))
            + (tr(" · 16 bits") if options["depth"] == 16 else ""))
        width = options["width"] or self.document["w"]
        height = options["height"] or self.document["h"]
        self.dimensions_note.setText(f"{width} × {height} px")
        self.resample.setEnabled(bool(options["width"]))
        self.preview.transparent = options["transparent"] and not jpeg
        self.preview.update()
        self.size_note.setText(self._size_label("…"))
        if self.isVisible():  # só estima com o diálogo aberto (o motor pode já ter sido fechado)
            self.estimate_timer.start()

    def showEvent(self, event):
        super().showEvent(event)
        self.estimate_timer.start()

    def done(self, result):
        self.estimate_timer.stop()
        super().done(result)

    def _estimate(self):
        o = self.options()
        size = self.engine.export_estimate(o)
        self.estimated = size
        self.size_note.setText(self._size_label(file_size_text(size)))

    def _size_label(self, value):
        """No diálogo estreito o rótulo encurta para caber ao lado do formato e das dimensões."""
        self.size_note.setToolTip(tr("Tamanho estimado do arquivo"))
        return (tr("Tamanho estimado ") if self.width() >= 760 else "") + value

    def resizeEvent(self, event):
        super().resizeEvent(event)
        if getattr(self, "estimated", None) is not None:
            self.size_note.setText(self._size_label(file_size_text(self.estimated)))

    def options(self):
        width, height = self.width_field.value(), self.height_field.value()
        same = (width, height) == (self.document["w"], self.document["h"])
        opaque = self.format() in OPAQUE_FORMATS
        return {
            "format": self.format(),
            "quality": self.quality.value(),
            "width": 0 if same else width,
            "height": 0 if same else height,
            "resample": RESAMPLES[self.resample.currentIndex()][1],
            "transparent": not opaque and (self.transparent.isChecked() or self.format() == FORMAT_PSD),
            "depth": DEPTHS[self.depth.currentIndex()][1] if self.format() in DEPTH16_FORMATS else 8,
        }


def export_dialog(parent, engine, document, *, quality=90, light=False):
    """Mostra o diálogo; devolve options() ao confirmar ou None."""
    dialog = ExportDialog(parent, engine, document, quality=quality, light=light)
    return dialog.options() if dialog.exec() else None
