"""Paleta de comandos: Exibir → Paleta de comandos… (Ctrl+Shift+P), a busca no centro
da barra de título e o atalho da tela inicial abrem a mesma lista de ações dos menus."""

from ui.components.command_palette import CommandPalette


def install(window):
    palette = CommandPalette(window.editor_menu.menus, light=window.light, parent=window)
    window.command_palette = palette

    def open_palette():
        palette.light = window.light
        palette.open_over(window)

    window.add_action(
        "Exibir", "view.command_palette", "Paleta de comandos…", open_palette,
        shortcut="Ctrl+Shift+P", separator=True,
    )
    if window.title_bar is not None:
        window.title_bar.commandPaletteRequested.connect(open_palette)
    window.welcome.paletteRequested.connect(open_palette)
