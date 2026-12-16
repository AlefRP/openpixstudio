"""Cores e medidas semânticas do OpenPix Studio, usadas pelos widgets e pelo canvas.

Valores da identidade visual do OpenPix Studio (temas Tinta e Papel): neutros sem
desvio de matiz, o documento sempre na área mais escura, e o violeta da marca só
onde há ação ou estado ativo. `accent` (estado: ferramenta e aba ativas, foco) é
um tom mais claro que `primary` (botão principal) no tema escuro; no claro os dois
coincidem.

Os nomes abaixo são nossos; widgets nunca escrevem uma cor nem um número direto.
Cores com transparência ficam em #AARRGGBB (QColor lê esse formato) e vão para as
folhas de estilo por `ui.style.qss_color`, que as traduz para rgba().

METRICS, SPACE, RADIUS e FONT guardam as medidas do design: alturas de barra,
tamanhos de controle, a grade de 4, os raios e os tamanhos de texto. Componentes
e folha de estilos leem daqui em vez de repetir números.
"""
from dataclasses import dataclass, replace


@dataclass(frozen=True)
class ThemeTokens:
    shell: str           # barras: título, opções, ferramentas, status (bg-shell)
    panel: str           # painéis laterais (bg-panel)
    surface: str         # cartões e botões sobre o painel (bg-surface)
    raised: str          # menus, dicas, paleta de comandos e diálogos (bg-raised)
    editor: str          # tela inicial e aba de documento ativa (bg-editor)
    canvas: str          # área em volta do documento (bg-canvas)
    field: str           # campos de entrada (bg-field)
    text: str
    strong: str          # títulos, valores e item ativo (text-strong)
    muted: str           # texto secundário e ícones em repouso (text-muted)
    border: str          # divisórias (line)
    control_border: str  # contorno de campos e botões secundários (line-strong)
    hover: str
    selected: str        # fundo de item selecionado: neutro, nunca vermelho
    accent: str          # aba/ferramenta ativa, foco, preenchimento de controle
    accent_soft: str     # fundo da ferramenta ativa e de aviso em destaque
    accent_line: str     # contorno de cartão escolhido e de aviso em destaque
    link: str            # links (legível sobre o fundo do tema)
    primary: str         # botão principal (um por tela)
    primary_hover: str
    ok: str              # sucesso: passo concluído, variação positiva
    warn: str            # atenção sem erro
    check_a: str         # xadrez de transparência, casa clara
    check_b: str         # xadrez de transparência, casa escura
    ruler: str
    tick: str            # marcas das réguas
    on_accent: str       # texto sobre accent/primary (on-primary)


# A marca é um O de pixels sobre uma placa violeta, com os três subpixels de uma
# tela no canto aberto. O violeta da placa (BRAND) é claro demais para levar texto
# branco (4,3:1), então o botão principal usa o tom fundo da mesma família, que dá
# 5,9:1; a placa só carrega formas grandes, onde o mínimo é 3:1.
BRAND = '#7c5cff'          # placa da marca (assets/brand*.svg)
BRAND_DEEP = '#6246ea'     # botão principal nos dois temas
BRAND_LIGHT = '#9b87ff'    # destaque de estado no tema escuro
SUBPIXEL = ('#ff5c7a', '#3ddc97', '#4ea8ff')  # R, G e B do canto aberto da marca


def _alpha(color, fraction):
    """Mesma cor com transparência, em #AARRGGBB: o formato que QColor lê."""
    return f"#{round(255 * fraction):02x}{color.lstrip('#')}"


# Tinta: neutros de grafite, o documento no tom mais escuro e o violeta só em ação
# e estado. Valores das pranchas "Programa" da identidade.
INK = ThemeTokens(
    shell='#1e1e20', panel='#252527', surface='#2c2c2f', raised='#2e2e31',
    editor='#1b1b1d', canvas='#161617', field='#18181a',
    text='#d6d6d8', strong='#f4f4f5', muted='#a0a0a6',
    border='#323235', control_border='#404044',
    hover=_alpha('#ffffff', 0.06), selected=_alpha('#ffffff', 0.10),
    accent=BRAND_LIGHT, accent_soft=_alpha(BRAND_LIGHT, 0.16), accent_line=_alpha(BRAND_LIGHT, 0.55),
    link='#b3a4ff', primary=BRAND_DEEP, primary_hover='#583fd3',
    ok=SUBPIXEL[1], warn='#f5a524', check_a='#2e2e31', check_b='#262628',
    ruler='#1e1e20', tick='#404044', on_accent='#ffffff',
)
# Papel: no tema claro a área em volta do documento é um cinza claro, e não branco:
# a maioria dos documentos é branca e sumiria no fundo.
PAPER = ThemeTokens(
    shell='#f4f4f5', panel='#fafafa', surface='#f0f0f2', raised='#ffffff',
    editor='#ffffff', canvas='#e8e8ea', field='#ffffff',
    text='#3f3f46', strong='#18181b', muted='#5f5f66',
    border='#e4e4e7', control_border='#d4d4d8',
    hover=_alpha('#000000', 0.04), selected=_alpha('#000000', 0.06),
    accent=BRAND_DEEP, accent_soft=_alpha(BRAND_DEEP, 0.10), accent_line=_alpha(BRAND_DEEP, 0.50),
    link='#5136d6', primary=BRAND_DEEP, primary_hover='#583fd3',
    ok='#17864f', warn='#b26b00', check_a='#ffffff', check_b='#e7e7ea',
    ruler='#f4f4f5', tick='#d4d4d8', on_accent='#ffffff',
)


def tokens(light: bool = False) -> ThemeTokens:
    return PAPER if light else INK


# ---------------------------------------------------------------------------
# Medidas
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class Spacing:
    """Grade de 4 do design: folga entre ícone e rótulo, controles, grupos, seções."""
    x1: int = 4    # entre ícone e rótulo pequeno
    x2: int = 8    # entre botões; gap padrão de controles
    x3: int = 12   # padding de painel e entre campos
    x4: int = 16   # padding de diálogo e de cartão compacto
    x6: int = 24   # entre grupos de um diálogo
    x8: int = 32   # margem lateral
    x12: int = 48  # entre seções da tela inicial
    x16: int = 64  # entre seções grandes


@dataclass(frozen=True)
class Radius:
    """Raios do design. `control` e `chip` são os dois valores intermediários que
    os desenhos usam em item de menu/amostra (5) e ferramenta/segmentado (7)."""
    xs: int = 4       # teclas, selos de camada, miniaturas
    control: int = 5  # item de menu, amostra, cor de frente/fundo
    sm: int = 6       # campos e botões
    chip: int = 7     # ferramenta, chip da barra de opções, segmentado, linha de camada
    md: int = 8       # item de lista, aviso
    lg: int = 10      # cartões de predefinição
    xl: int = 12      # diálogos e janelas flutuantes
    pill: int = 999   # selos de versão e chips


@dataclass(frozen=True)
class FontSizes:
    """Tamanhos em px lógicos. O Qt só desenha tamanhos inteiros, então 10,5 do
    design vira 10 em `section`/`kbd` e 11,5 vira 12 em `mono`: a ordem entre
    rótulo de seção, rótulo de campo e valor numérico fica preservada."""
    display: int = 28  # nome do programa na tela inicial e em Sobre
    heading: int = 18  # seções de Preferências
    title: int = 13    # título de diálogo e de painel
    menu: int = 13     # itens da barra de menus (12,5 no design)
    table: int = 13    # tabela de recentes da tela inicial (12,5 no design)
    home_title: int = 22  # nome do programa na tela inicial
    home_section: int = 14  # "Recentes" e outros títulos da tela inicial
    body: int = 12     # texto padrão da interface
    label: int = 11    # rótulos de campo, em muted
    section: int = 10  # rótulo de seção, caixa alta (10,5 no design)
    mono: int = 12     # valores numéricos, tamanhos, zoom (11,5 no design)
    kbd: int = 10      # teclas de atalho (10,5 no design)


@dataclass(frozen=True)
class Metrics:
    """Alturas de barra, larguras de área e tamanhos de controle, em px lógicos."""

    # barras e áreas da janela
    title_bar: int = 40
    home_sidebar: int = 240    # barra lateral da tela inicial
    home_row: int = 34         # botão e item de navegação da tela inicial
    home_content: int = 1040   # largura máxima do conteúdo da tela inicial
    recent_row: int = 40       # linha da tabela de recentes
    recent_head: int = 32      # cabeçalho da tabela de recentes
    filter_field: int = 240    # largura do campo de filtro dos recentes
    options_bar: int = 44
    toolbox: int = 48          # largura da caixa de ferramentas
    document_tabs: int = 36
    status_bar: int = 26
    panel: int = 304           # largura dos painéis à direita
    panel_tabs: int = 36
    panel_footer: int = 38
    ruler: int = 18
    caption_button: int = 46   # largura de minimizar/maximizar/fechar

    # controles
    button: int = 30           # botão com texto
    field: int = 28            # campo de entrada e campo de opção
    field_pad: int = 9         # recuo lateral dentro de um campo
    icon_button: int = 28      # botão só de ícone
    small_button: int = 24     # botão de ícone dentro de um painel
    tiny_button: int = 20      # zoom na barra de status
    tool_w: int = 34           # botão de ferramenta
    tool_h: int = 32
    segment: int = 24          # item de um controle segmentado
    tab: int = 30              # aba de painel
    search: int = 26           # altura da busca de comandos
    search_width: int = 420    # largura da busca de comandos
    menu_item: int = 26        # item da barra de menus

    # lista de camadas
    preset_card: int = 116     # cartão de predefinição do Novo documento
    preset_outline: int = 56   # contorno proporcional dentro do cartão
    layer_row: int = 42
    layer_indent: int = 28     # recuo de uma camada dentro de um grupo
    layer_thumb_w: int = 36
    layer_thumb_h: int = 26
    mask_thumb: int = 26

    # ícones (Lucide, traço 1,75)
    icon: int = 16             # ícone na interface
    icon_small: int = 14       # dentro de botões e campos
    brand: int = 18            # marca na barra de título
    brand_welcome: int = 46    # marca na tela inicial

    # detalhes
    accent_bar: int = 2        # traço da aba e da camada ativas
    separator: int = 20        # largura do separador da caixa de ferramentas
    hairline: int = 1
    checker: int = 12          # lado da casa do xadrez de transparência


SPACE = Spacing()
RADIUS = Radius()
FONT = FontSizes()
METRICS = Metrics()


# Cores de destaque das Preferências: (nome, base, destaque no escuro, link no
# escuro, link no claro). A base vale para o botão principal nos dois temas e
# para o destaque no tema claro; branco sobre ela tem contraste ≥ 4,5:1. No tema
# escuro o destaque é um tom mais claro, para traços finos de 2 px continuarem
# visíveis sobre bg-shell. A marca (assets/brand*.svg) continua no violeta BRAND.
ACCENTS = {
    "violeta": ("Violeta", BRAND_DEEP, BRAND_LIGHT, '#b3a4ff', '#5136d6'),
    "azul": ("Azul", '#2f6fdb', '#5b93f0', '#7fb0ff', '#1f57b8'),
    "verde": ("Verde", '#1a7f53', '#35b87c', '#6fd3a3', '#146b45'),
    "vermelho": ("Vermelho", '#d93a40', '#ef5257', '#ff8a8e', '#b8262c'),
    "petroleo": ("Petróleo", '#0e7c86', '#27adb8', '#5ed3dc', '#0a616a'),
    "grafite": ("Grafite", '#5a5a5a', '#9a9aa2', '#d0d0d0', '#3b3b3b'),
}
DEFAULT_ACCENT = "violeta"
_accent = DEFAULT_ACCENT


def _darker(hex_color, factor=0.9):
    """Mesma cor um pouco mais escura (passar o mouse no botão principal)."""
    value = int(hex_color.lstrip("#"), 16)
    channels = [round(((value >> shift) & 0xFF) * factor) for shift in (16, 8, 0)]
    return "#" + "".join(f"{c:02x}" for c in channels)


def use_accent(key):
    """Troca o destaque dos dois temas; chave desconhecida volta ao violeta da marca.

    Quem chama reaplica o tema (style.theme) para a folha de estilos usar as cores novas.
    """
    global INK, PAPER, _accent
    key = key if key in ACCENTS else DEFAULT_ACCENT
    _, base, dark_accent, dark_link, light_link = ACCENTS[key]
    hover = _darker(base)
    INK = replace(
        INK, accent=dark_accent, accent_soft=_alpha(dark_accent, 0.15),
        accent_line=_alpha(dark_accent, 0.55),
        primary=base, primary_hover=hover, link=dark_link,
    )
    PAPER = replace(
        PAPER, accent=base, accent_soft=_alpha(base, 0.10), accent_line=_alpha(base, 0.50),
        primary=base, primary_hover=hover, link=light_link,
    )
    _accent = key
    return key


def current_accent():
    return _accent


def accent_base():
    """Cor base do destaque escolhido: a mesma nos dois temas."""
    return ACCENTS[_accent][1]
