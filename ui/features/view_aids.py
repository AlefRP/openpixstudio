"""View overlays and histogram coordination, with no document mutation."""

from PySide6.QtCore import QObject
from PySide6.QtWidgets import QInputDialog
from ui.translations import tr
from ui.components.histogram import HistogramPanel


class ViewAids(QObject):
    def __init__(self, window):
        super().__init__(window)
        self.window = window
        self.histogram = HistogramPanel()
        self.key = None
        tabs = window.studio.document_tabs
        self.tab_index = tabs.addTab(self.histogram, tr("Histograma"))
        self.histogram.sourceChanged.connect(self.update_histogram)
        tabs.currentChanged.connect(self.update_histogram)
        window.stateRefreshed.connect(self.sync)
        for key, label, attribute, shortcut in (
            ("grid", "Grade", "show_grid", "Ctrl+'"),
            ("pixel_grid", "Grade de pixels", "show_pixel_grid", None),
        ):
            action = window.add_action("Exibir", "view." + key, label, lambda: None, shortcut=shortcut)
            action.setCheckable(True)
            action.setChecked(getattr(window.canvas, attribute))
            action.toggled.connect(lambda checked, attr=attribute: self.set_overlay(attr, checked))
        window.add_action("Exibir", "view.grid_spacing", "Espaçamento da grade…", self.grid_spacing)
        window.add_action("Exibir", "view.histogram", "Histograma", self.show_histogram)

    def set_overlay(self, attribute, checked):
        setattr(self.window.canvas, attribute, checked)
        self.window.canvas.update()

    def grid_spacing(self):
        step, ok = QInputDialog.getInt(self.window, tr("Grade"), tr("Espaçamento (px):"), self.window.canvas.grid_step, 1, 4096)
        if ok:
            self.window.canvas.grid_step = step
            self.window.canvas.update()

    def show_histogram(self):
        self.window.studio.show()
        self.window.studio.document_tabs.setCurrentIndex(self.tab_index)
        self.update_histogram()

    def sync(self, state):
        self.histogram.plot.light = self.window.light
        self.histogram.plot.update()
        self.update_histogram()

    def update_histogram(self, *_):
        if self.window.studio.document_tabs.currentIndex() != self.tab_index:
            return
        doc = self.window.data.get("doc")
        layer_only = self.histogram.source.currentIndex() == 1
        key = (doc["id"], doc["version"], doc["active"], layer_only) if doc else None
        if key != self.key or doc is None:
            self.key = key
            bins, _ = self.window.engine.histogram(layer_only) if doc else (None, 0)
            self.histogram.set_data(bins, self.window.light)
