"""Fluxos da interface que não são comandos do motor: texto, transformação,
modificação da seleção e máscara de camada. Os algoritmos continuam no C;
aqui ficam só os diálogos e a ligação com os menus."""

from ui.features.layer_tools import install as _install_layer_tools
from ui.features.text import install as _install_text
from ui.features.structured_layers import install as _install_structured_layers
from ui.features.basic_editing import install as _install_basic_editing
from ui.features.channels import install as _install_channels
from ui.features.file_extras import install as _install_file_extras
from ui.features.guides import install as _install_guides
from ui.features.layers_compose import install as _install_layers_compose
from ui.features.layer_styles import install as _install_layer_styles
from ui.features.content_aware import install as _install_content_aware
from ui.features.refine_selection import install as _install_refine_selection
from ui.features.liquify import install as _install_liquify
from ui.features.color_lookup import install as _install_color_lookup
from ui.features.actions import install as _install_actions
from ui.features.smart_objects import install as _install_smart_objects
from ui.features.command_palette import install as _install_command_palette
from ui.features.preferences import install as _install_preferences
from ui.features.libraries import install as _install_libraries
from ui.features.gradients import install as _install_gradients
from ui.features.brush_presets import install as _install_brush_presets
from ui.features.swatch_files import install as _install_swatch_files
from ui.features.recovery import install as _install_recovery
from ui.features.multi_layers import install as _install_multi_layers
from ui.features.doc_panels import install as _install_doc_panels
from ui.features.control import install as _install_control


def install_features(window):
    """Registra as ações de cada fluxo nos menus e na paleta da janela."""
    _install_text(window)
    _install_layer_tools(window)
    _install_structured_layers(window)
    _install_basic_editing(window)
    _install_content_aware(window)  # preencher e escalar pelo conteúdo (especificacao/24)
    _install_refine_selection(window)  # refinar seleção (especificacao/24)
    _install_liquify(window)  # Liquefazer, no fim do menu Filtro (especificacao/25)
    _install_color_lookup(window)  # Consulta de cores (.cube), no fim de Imagem › Ajustes (especificacao/29)
    _install_actions(window)  # Ações e lote, em Arquivo › Automatizar (especificacao/31)
    _install_smart_objects(window)  # Camada › Objeto inteligente (especificacao/32)
    _install_layers_compose(window)
    _install_layer_styles(window)  # estilos de camada (especificacao/23)
    _install_guides(window)
    _install_channels(window)
    _install_multi_layers(window)  # vincular, alinhar e distribuir as escolhidas (especificacao/21)
    _install_doc_panels(window)  # Navegador/Info e Canais; depois de channels (Salvar seleção)
    _install_file_extras(window)
    _install_libraries(window)  # pontas e padrões (especificacao/19)
    _install_gradients(window)  # editor de degradê da ferramenta
    _install_brush_presets(window)  # predefinições de pincel
    _install_swatch_files(window)  # amostras .aco/.ase
    _install_control(window)  # janela aberta para openpixstudio-cli --bridge; antes das preferências
    _install_recovery(window)  # cópias para recuperação; antes das preferências, que ajustam o intervalo
    _install_preferences(window)  # depois de guias e recentes: reusa as ações de encaixe
    _install_command_palette(window)  # por último: a paleta lista as ações dos outros fluxos
