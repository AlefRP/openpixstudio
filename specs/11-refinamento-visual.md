# Refinamento visual do espaço de trabalho

Direção: densidade de editor de imagens, tema grafite com hierarquia tonal próxima
da referência VS Code e tema branco correspondente. Tipografia legível, ícones
em alvos maiores, cantos discretos e acento vermelho da marca reservado a ações e seleção translúcida de controles.
Os tokens próprios ficam em `ui/themes.py`, compartilhados por widgets e canvas.
Manter C11 no motor e os comandos existentes. Após a autorização para usar outras
tecnologias na interface, adotar Qt 6 Widgets com PySide6. O frontend C anterior foi retirado. Nenhum processamento de pixels em Python.

- Barras superiores compactas; ferramentas em uma coluna, duas quando necessário.
- Caixa de ferramentas em grupos (`ui/components/toolbox.py`, `TOOL_LAYOUT`): o botão mostra a
  última ferramenta do grupo e um triângulo no canto indica as outras; segurar, clicar com o
  botão direito ou clicar no triângulo abre o submenu. Ativa: fundo neutro, ícone forte e barra
  vermelha à esquerda. Repetir o atalho alterna dentro do grupo (`tool_for_key`).
- Design system "OpenPix Studio — redesign" (26/11/2026): tokens de `ui/themes.py` (seleção neutra,
  destaque `#6246EA` só no ativo e no botão principal), busca de comandos no centro da barra de
  título (Ctrl+Shift+P), abas de painel em caixa alta, tela inicial com Iniciar, Recentes,
  Tamanhos rápidos e Atalhos, barra de status de 22 px.
- Diálogos do design (27/11/2026): Novo documento (categorias, cartões de formato, unidades pela
  resolução, orientação, fundo branco/preto/transparente/cor de fundo, nome); Exportar (prévia,
  formato segmentado, qualidade só no JPG, transparência fora do JPG, tamanho e reamostragem,
  tamanho estimado); efeitos com a coluna OK/Cancelar/Redefinir/Visualizar e Curvas com
  predefinições, canais, Automático e Entrada/Saída; Preferências com busca, tema (inclusive
  seguir o sistema), cor de destaque, encaixe, qualidade JPEG e recentes. Só aparecem opções
  que o motor cumpre: nada de perfil de cor, metadados, densidade ou mapa de atalhos.
- Painel de cores dimensionado à altura disponível, sem perder RGB e hexadecimal.
- Histórico compacto em telas pequenas; camadas recebem o espaço restante.
- Abas com nome, zoom e RGB/8; lista de documentos acessível quando não couberem.
- Tela inicial sem brilho ou sombras pesadas, com abrir/criar e formatos rápidos
  que abrem o diálogo de criação com dimensões preenchidas.
- Rótulos longos ficam dentro de sua área; ícones têm margem uniforme.
- Marca OpenPix Studio em SVG: O de pixels brancos num quadrado arredondado violeta (`#7C5CFF`), com os subpixels R/G/B no canto aberto; gerar PNG/ICO de 16, 24, 32, 48, 64, 128 e 256 px
  na área externa de build e revisar a leitura nas menores escalas.
- Dock lateral destacável e redimensionável; cores e camadas divididas por um splitter.
- Histórico e camadas em abas; parâmetros de ferramenta excedentes no menu de expansão.
- DPI do Qt em coordenadas lógicas; validar em 100%, 150% e 200%.
- Salvar geometria, tema e disposição dos painéis nas preferências do usuário.
- Validar capturas reais nos temas claro/escuro, em 1440×900, 1000×700 e
  800×500, incluindo documento aberto e diálogo.

Referências visuais consultadas:
- https://github.com/storytold/photocraft e sua documentação pública ui-design.md
  (clone local, fora do repositório).
- https://docs.krita.org/en/user_manual/getting_started/navigation.html
- https://s3-eu-west-1.amazonaws.com/affinity-docs/help/photo/en-US.lproj/pages/Workspace/atAglance.html
- https://doc.qt.io/qtforpython-6/overviews/qtdoc-highdpi.html
- https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/dark_modern.json
- https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/light_modern.json

Validação funcional: testes Qt/native de pintura, undo/redo, camadas, seleção entre
documentos, save/reload UTF-8, exportação e efeitos confirmados/cancelados. O objetivo
é familiaridade visual e comportamento adaptável; não equivalência integral a um
produto comercial.

Implementação própria da interface; nenhuma dependência de execução em material de
análise.
