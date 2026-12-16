# Arquitetura do Alpha Pix

A interface principal é Qt Widgets, organizada em componentes Python. O motor de
pixels, ferramentas de pintura, composição, transformações e histórico permanece
em C11. Qt também fornece o renderizador nativo de fontes usado para inserir texto.
Python coordena eventos e dados; não percorre pixels para implementar efeitos.

## Dependências

As setas abaixo significam «depende de»:

```text
ui/window -> ui/features + ui/components
ui/features + ui/components/canvas -> ui/native -> bridge -> editor -> io -> core

```

Os componentes Qt recebem snapshots e emitem sinais; `Window` conecta essas
intenções às operações. O núcleo nunca importa Qt, GLFW ou Python.

É um monólito modular: um processo, um build, módulos com fronteiras verificadas.
`tools/check_architecture.py` (coberto por `tests/test_architecture.py`) recusa
qualquer include ou import que suba de camada:

```text
C       core  <-  io  <-  editor  <-  bridge
Python  paths, themes  <-  brand, style, native, translations  <-  components  <-  dialogs
        <-  features  <-  window  <-  main
        (installer: programa à parte no nível de main; usa marca, estilo e barra de título,
         nunca a janela do editor nem o motor)
```

Módulos do mesmo nível podem se usar; um módulo novo em `ui/` precisa declarar seu
nível em `UI_LEVELS`. Só `ui/native.py` carrega a biblioteca e usa símbolos `qx_*`.

| Módulo | Responsabilidade e contrato |
| --- | --- |
| `src/core` | Rasters, máscaras, composição, mesclagem, pintura e geometria. Sem UI ou histórico de eventos da aplicação. |
| `src/io` | Leitura/escrita de imagens e `.apx`; caminhos UTF-8. |
| `src/editor` | Sessões, ferramentas e operações com validação e histórico. |
| `src/bridge` | Ponte C opaca, metadados e buffers de apresentação. |
| `src/core/px_gpu.*` | Ganchos opcionais de aceleração de efeitos e composição plana; o núcleo não conhece OpenCL nem Qt. |
| `src/bridge/bridge_gpu.c` | Acelerador OpenCL 1.2 carregado em tempo de execução (desfoques gaussiano/caixa e composição plana de 27 modos na GPU, cache de buffers com orçamento de VRAM, fallback CPU), registrado por `bridge.c`. |
| `src/editor/editor_settings.c` | Tabela das opções de ferramenta e de preferência: nome, tipo, faixa e campo; `qx_setting`, o estado e o catálogo leem daqui. |
| `ui/native.py` | Declaração de tipos ABI, chamadas e tempo de vida de buffers. |
| `ui/window.py` | Coordenador de sessões, diálogos desktop e ciclo de vida. |
| `ui/components/actions.py` | Registro compartilhado de ações, atalhos e habilitação; extensão por chave estável para ações desktop. |
| `ui/components/workspace.py` | Abas de documento e tela inicial (Iniciar, Recentes, Tamanhos rápidos, Atalhos). |
| `ui/components/toolbox.py` | Caixa de ferramentas em grupos com submenu (setinha), cores de frente/fundo; uma ou duas colunas. |
| `ui/components/command_palette.py` | Paleta de comandos: busca, sem acentos, as ações dos menus; a feature `command_palette.py` a liga à barra de título e a Ctrl+Shift+P. |
| `ui/components/tool_options.py` | Parâmetros contextuais de cada ferramenta; tipo e faixa vêm do catálogo do motor. |
| `ui/components/studio.py` | Cores, camadas e histórico, emitindo intenções de edição. |
| `ui/components/status.py` | Informações do documento e mensagens do motor. |
| `ui/dialogs` | Diálogos de documento e efeitos com confirmação/cancelamento. |
| `ui/dialogs/document.py` | Novo documento: categorias e predefinições, unidades px/cm/mm/pol pela resolução, orientação e fundo; só devolve a escolha (`spec()`), o coordenador chama `qx_new_document`. |
| `ui/dialogs/export.py` | Exportar: prévia, PNG/JPG/TIFF/BMP/TGA, qualidade, transparência, tamanho com reamostragem e tamanho estimado (`qx_export_estimate`, ~256 mil px extrapolados pela área). |
| `ui/dialogs/effects.py` | Diálogo único dos efeitos pelo catálogo; Curvas com predefinições, canais, Automático, Entrada/Saída e Visualizar (`qx_effect_preview`); prévia em fatias de 30 ms (`qx_effect_step`). |
| `ui/dialogs/preferences.py`, `ui/features/preferences.py` | Preferências (Ctrl+K): tema escuro/claro/sistema, cor de destaque (`themes.use_accent`), encaixe, qualidade JPEG e recentes, gravados em QSettings. |
| `src/io/px_image.c` | `PxExportOptions`: codifica em memória (`px_image_encode`), grava de forma atômica e estima o tamanho; `px_tiff_encode` alimenta o TIFF. |
| `ui/features` | Fluxos desktop de texto e transformação, sem duplicar o algoritmo nativo. |
| `ui/components/canvas.py`, `ui/components/canvas_gl.py` | Canvas com QPainter/QImage, réguas e overlays; variante QOpenGLWidget usa GPU quando há contexto e cai no QWidget software (`ALPHAPIX_CANVAS=software` desliga); imagens com mais de 4096 px por lado são desenhadas em blocos de 4096 px na GPU; entrada e coordenadas no canvas. |
| `ui/themes.py`, `ui/style.py` | Tokens grafite/branco e aplicação consistente em widgets/canvas. |
| `ui/paths.py`, `tools/workspace-paths.ps1` | Resolução consistente da área externa de trabalho. |
| `ui/translations.py` | Tradução pt-BR dos textos do próprio Qt (botões padrão, diálogos de arquivo/cor). |
| `ui/installer` | Instalador/desinstalador (todos os usuários ou só o usuário): `system.py` (arquivos, atalhos, registro, elevação) e `wizard.py` (janela no estilo do app). |
| `tools/check.ps1` | Verificação completa: fronteiras, build com `-Werror`, testes nativos e Qt. |

## Um único frontend

Qt é o frontend do Alpha Pix. O antigo aplicativo C, seus widgets, plataforma,
GLFW/Nuklear e gerador de atlas foram retirados; nenhum deles era carregado pelo Qt.
`src/editor` mantém as operações e ferramentas compartilhadas, consumidas pela ABI.
A persistência desktop usa QSettings; o serializador INI exclusivo do frontend antigo
foi retirado. IDs de comandos e ABI foram preservados. Com a mudança de nome para Alpha Pix, o
projeto passou a `.apx` (`APX1`), lendo ainda `.phx`/`PHX1`, e as preferências passaram
a `AlphaPix/AlphaPix`, copiadas uma vez da chave antiga `PhotoX/Studio`.

`ui` é um pacote Python, iniciado por `python -m ui`. Imports usam `ui.*`, sem
injetar módulos genéricos no caminho da aplicação. Organização:

- `ui/main.py` inicializa Qt, motor e argumentos; `ui/window.py` coordena os fluxos.
- `ui/components` contém widgets, canvas, cores, curvas e controles de parâmetros.
- `ui/dialogs` contém criação/redimensionamento e confirmação/cancelamento de efeitos.
- `ui/features` registra fluxos desktop como texto e operações de camada.
- `ui/native.py` concentra ABI e cópias de buffers; `ui/paths.py` resolve recursos.
- `ui/brand.py`, `ui/themes.py` e `ui/style.py` definem identidade e aparência.

## Estado, buffers e histórico

- RGBA8, alfa não premultiplicado, origem superior esquerda. A interpolação da
  transformação premultiplica temporariamente para evitar halos em transparência.
- Rasters e máscaras têm contagem de referências; snapshots compartilham dados
  até uma edição solicitar uma cópia exclusiva. Caminho de forma, dados de texto e
  objeto inteligente (original + cantos) são imutáveis e também compartilhados; quem
  muda a geometria da camada troca a referência (`px_doc_*` leva caminho e cantos junto).
- A thread da UI possui o editor. Os contadores não são atômicos; tarefas OpenMP
  processam pixels independentes sem mudar referências ou widgets.
- Operações validam dimensões, argumentos, offsets e estado antes de publicar a
  alteração. Transformação/inserção falhas não deixam alterações parciais.
- Um gesto de carimbo ou transformação confirmada entra uma vez no histórico.
  Identidade não deve criar um estado sem alteração. Cancelar uma prévia restaura
  a origem, não uma sequência de resultados reamostrados.
- `Session.version` invalida a imagem apresentada; `Session.dirty` limita a
  recomposição no C. Quem muda pixels informa onde (`session_invalidate`) ou invalida
  tudo; área vazia significa que nada visível mudou. O cache de seleção usa sessão e
  serial do histórico.
- Ponteiros de composição, miniatura e contorno pertencem ao motor. A UI copia
  buffers temporários antes de outra chamada que possa reutilizá-los. O canvas mantém
  a própria cópia e pede `qx_pixels_since`: cada recomposição é um quadro numerado com a
  área refeita, e ele copia só a união das áreas desde o último quadro que copiou
  (tudo se for outro documento, outro tamanho ou um quadro antigo demais).
- Composição com estrutura (`src/core/px_composite.c`): quando o halo é local, compõe em
  blocos de 512 × 512 px (cada bloco lê o próprio + halo); o resultado é o mesmo da
  composição inteira e a memória temporária fica limitada. Ajustes não locais mantêm o
  documento inteiro. Documentos planos seguem por linha, com acumulador por linha.
- Composição plana na GPU (`src/bridge/bridge_gpu.c`): regiões com pelo menos 2 000 000 px
  de documentos sem estrutura usam OpenCL (todos os 27 modos, máscara, Dissolver e
  deslocamento; paridade de até 1 nível com o CPU); fora disso ou sem GPU, CPU.
- Prévia de efeito (`src/editor/preview.c`): efeitos de alcance finito
  (`px_effect_reach` >= 0) recalculam só camada ∩ seleção, em blocos de 512 px lidos
  com a folga do alcance. Com `qx_effect_step(ms)` cada mudança calcula até esse tempo,
  os blocos da vista primeiro, e a UI pede o resto entre eventos; confirmar termina
  tudo. Cada bloco lê só o original, então o resultado não depende da vista nem do
  tempo (de uma vez ou em fatias, byte a byte o mesmo); comparado a uma passada única
  na camada inteira, difere até 2 níveis em pixels semitransparentes de desfoques
  (arredondamento da soma corrida). Efeitos não locais seguem na camada inteira.
- Prévia de transformação (`EditPreviewFrame`, `src/editor/edit_transform.c`): a ponte
  guarda a moldura entre quadros; o primeiro compõe o documento inteiro, os seguintes
  só a união de onde a moldura diferia do documento com onde passa a diferir
  (retângulo da camada ∪ destino, mais o halo). `qx_transform_preview_area` diz o que
  foi refeito, e `ui/features/transform.py` copia só isso. Mudar o documento, a camada
  ou a geometria ficar inválida recomeça a moldura.

## Extensão de recursos

Uma operação nova começa no módulo que conhece seus dados. O algoritmo fica no
core; a validação do estado aberto e o histórico ficam no editor. Uma função ABI
pequena entrega esse comportamento à UI. Assinatura C e `ctypes` mudam juntas.

Ferramentas de gesto implementam `ToolOps`; o carimbo reutiliza o espaçamento e a
cobertura do motor de pincel. Ações desktop registram menu, atalho, callback e
predicado com `Window.add_action`, sem acrescentar outro ramo ao dispatcher.
Números existentes de ferramenta/comando não devem mudar silenciosamente.

Ajustes e filtros são registrados no núcleo (`src/core/fx/`, `PxEffectInfo`): cada
um descreve seus parâmetros, e a interface monta menus e diálogos pelo catálogo
(`qx_catalog`). Acrescentar um filtro não exige tocar no Qt.

As opções de ferramenta seguem o mesmo caminho: `src/editor/editor_settings.c` descreve
cada uma (nome, tipo, faixa e o campo onde o valor fica). `qx_setting` grava por essa
tabela, o estado JSON lê por ela e `qx_catalog` a publica em `settings`; a barra de
opções lê tipo e faixa do catálogo e decide só o rótulo, a escala, a ordem e quais
ferramentas mostram o quê. As que dependem da ferramenta ativa (tolerância, contígua,
todas as camadas, opacidade do preenchimento e amostra) continuam compartilhando os
valores da varinha, do balde e do conta-gotas.

O texto é desenhado pelo Qt; o motor guarda os pixels e o JSON de origem na camada
(`PxLayer.source`), o que permite reabrir e editar. Camadas geradas recusam pintura
e efeitos até serem rasterizadas. Máscaras de camada (`PxLayer.mask`) acompanham o
raster em toda operação geométrica. Ambos persistem no `.apx` versão 2
([ficha 15](../specs/15-mascara-texto-e-efeitos.md)).

Grupos e camadas de ajuste pertencem ao modelo (`PxLayer.kind`, `parent_id`,
`adjustment`) e ao compositor; `px_doc_validate_structure` recusa ciclos, pais que
não são grupos e identificadores repetidos. Persistem no `.apx` versão 3
([ficha 09](../specs/09-formatos-de-arquivo.md)). Num documento com estrutura a
área suja cresce pelo halo da composição (`px_composite_halo`: soma dos alcances dos
ajustes espaciais e dos estilos), a mesma folga que a composição por região lê; com um
ajuste não local (equalizar, vinheta, deslocamentos) o documento inteiro é recomposto.

## Profundidade de cor (decisão de 17/11/2026)

O motor pode passar a ter 16 bits por canal. Até a leva 6 os pixels continuam RGBA8 não
premultiplicado, mas todo parâmetro novo que descreve cor ou medida é `float` 0..1 no motor
e `f32` no arquivo (especificação de preenchimento, posições de guia), para não precisar de
outra versão de formato quando os rasters ganharem profundidade. Código novo que percorre
pixels deve concentrar a conversão 8 bits ↔ float em `px_unit`/`px_byte`, onde a troca de
profundidade vai acontecer. Seleções e máscaras continuam de 8 bits nesta decisão.

## Leva 2: recorte, preenchimento, guias, canais e quatro cantos

- Núcleo: `PxLayer.clipped` e `px_doc_clip_base` (recorte), `PxLayerKind` `PX_LAYER_FILL` com
  `PxFillSpec` (`px_fill.h`), guias e canais em `PxDocument`, homografia em `px_transform.c`
  (`px_raster_warp`/`px_mask_warp`) e traço em máscara no mesmo motor de pincel
  (`px_stroke_begin_mask`).
- Editor: `edit_compose.*` (recorte, preenchimento), `edit_document.*` (guias, canais,
  máscara rápida, alvo do pincel), `edit_transform.*` (quatro cantos, transformar seleção),
  encaixe em `tool_snap_delta` (registro de ferramentas). A sessão guarda `quick_mask` e
  `paint_target`, que não entram no histórico.
- Ponte: `bridge_document.c` (ABI 4). A tinta da máscara rápida é aplicada em `qx_pixels`,
  só na imagem de apresentação.
- Interface: `ui/features/layers_compose.py`, `guides.py` (gestos nas réguas pelo canvas,
  que agora aceita interações extras em `Canvas.interactions`), `channels.py`,
  `file_extras.py` e os modos de `transform.py`.

## Leva 3: ponta, pressão e retoque

- Núcleo: o motor de pincel (`px_paint`) ganhou ponta elíptica, pressão interpolada por
  carimbo, suavização (`px_stroke_set_lag`/`px_stroke_catch_up`) e os modos de retoque
  (superexposição, subexposição, esponja, desfoque, nitidez, borrar e a marca da recuperação).
  `px_heal` faz a recomposição com bordas harmônicas, a busca automática de amostra e a
  correção da seleção. Sem novos rasters paralelos: cada traço continua com uma base retida
  e uma cópia exclusiva da camada.
- Editor: `tool_paint.c` (retoque, com no-op que devolve a camada intacta), `tool_heal.c`
  (manchas e pincel de recuperação, origem como no carimbo), `tool_patch.c` (correção).
  `Editor.pointer_pressure` acompanha cada evento de ponteiro.
- Ponte: ABI 6 com `qx_pointer_pressure`; opções de ponta e de retoque em `qx_setting` e no
  estado. Interface: barra de opções com o painel suspenso **Ponta** e pressão do tablet no
  canvas ([ficha 18](../specs/18-pincel-e-retoque.md)).

## Leva 3b: pincéis, seleção inteligente, bibliotecas e arquivos de apoio

- Núcleo: modos novos do mesmo `px_paint` (histórico, borracha de fundo, substituição de cor,
  padrão, simetria e ponta amostrada `PxBrush.tip`), `px_livewire` (bordas e caminho de custo
  mínimo), `px_redeye`, `px_select_grow_seeds` (seleção rápida), `px_erase_mask` (borracha
  mágica) e `PxGradient`/`PxFillSpec.pattern` em `px_fill`. A especificação de preenchimento
  retém o padrão (`px_fill_spec_copy`/`clear`): a camada continua válida se a biblioteca mudar.
- IO: `px_library` (PNG de pontas e padrões), `px_swatch` (`.aco`/`.ase`) e `.apx` versão 5.
- Editor: ferramentas `tool_{magnetic_lasso,quick_select,red_eye,magic_eraser}.c` no registro,
  gancho `hover` opcional em `ToolOps` (caminho vivo do laço), bibliotecas de pontas e padrões
  em `Editor` (`editor_library.c`), origem do pincel do histórico por serial do estado
  (`Session.history_source`) e cópias silenciosas para recuperação (`editor_save_recovery`).
- Ponte: ABI 7 (`bridge_library.c`, `qx_gradient_stops`, `qx_fill_pattern`, 95 floats em
  `qx_fill_layer`, `qx_swatches_*`, `qx_save_recovery`/`qx_open_recovery`).
- Interface: `ui/components/gradient_editor.py` (só edita a lista de paradas),
  `ui/dialogs/gradient.py`, e os fluxos `ui/features/{libraries,gradients,brush_presets,
  swatch_files,recovery}.py`. Arquivos do usuário ficam na pasta de dados (`biblioteca/`,
  `recuperacao/`); janelas sem restauração (testes, capturas) não leem nem gravam nada
  ([ficha 19](../specs/19-pinceis-selecao-e-bibliotecas.md)).

## Automação e linha de comando

- `ui/automation/` (nível 2, ao lado dos componentes): `schema.py` confere parâmetros,
  `session.py` é a sessão sobre um `Engine` sem janela, `commands/` o catálogo por família
  (cada módulo tem `build(session)`), `protocol.py` os transportes `serve` (JSON por linha)
  e `mcp` (JSON-RPC por stdio) e `cli.py` os subcomandos.
  `ui/cli.py` (nível 6, como `ui/main.py`) é a entrada: `python -m ui.cli`, `alpha-pix-cli.cmd` / `./alpha-pix-cli.sh` nas
  fontes e `alphapix-cli.exe` no pacote, gerado pelo mesmo `tools/alphapix.spec` que
  `AlphaPix.exe` (duas entradas, uma pasta `_internal`).
- A automação só traduz pedidos em chamadas da ABI; pixels continuam no C. Para fluxos de IA o
  motor oferece `qx_place` (arquivo → camada), `qx_insert_rgba` (memória → camada),
  `qx_selection_mask` e `qx_selection_set` (seleção ↔ máscara); ABI 9 com `qx_layers` e
  `qx_view` ([ficha 21](../specs/21-varias-camadas-e-paineis.md)).
- `serve` e `mcp` recebem pedidos de outro processo: leitura e gravação só nas pastas dadas ao
  iniciar, pedido de até 1 MiB, lote de até 256 passos, prévia de até 2048 px; nada além das
  respostas vai para a saída padrão ([ficha 20](../specs/20-automacao-e-linha-de-comando.md)).
- Janela aberta: `ui/features/control.py` (nível 4) é um `QTcpServer` em 127.0.0.1, desligado por
  padrão, com senha em arquivo da pasta do usuário (`paths.control_file()`); cada pedido roda na
  thread da interface sobre o `Engine` da janela, por uma `AutomationSession(live=True)` que não
  mexe na vista nem no encaixe do usuário. `ui/automation/bridge.py` é o cliente usado por
  `alphapix-cli --bridge`; o protocolo é o do `serve` (`protocol.respond`).

## Fronteiras que não confiam na entrada

- **Arquivo de projeto**: tamanhos, dimensões (pelo cabeçalho do PNG, antes de
  alocar), parâmetros de ajuste e hierarquia são conferidos; posições de camada são
  trazidas para `PX_LAYER_OFFSET_LIMIT`, o mesmo limite de mover/transformar/inserir.
  Um arquivo inválido falha inteiro, sem documento pela metade.
- **Gravação**: o projeto vai para `<arquivo>.tmp` e substitui o destino numa
  operação só (`px_write_file_atomic`); falha no meio preserva o arquivo anterior.
- **ABI `qx_*`**: índices fora da faixa, ponteiros nulos e números não finitos são
  ignorados; caminhos que não cabem em `Session.path` são recusados com mensagem.
  `px_clampf`/`px_clamp01` devolvem o limite inferior para NaN.
- **JSON de estado**: sempre UTF-8 válido (bytes inválidos viram U+FFFD) e sem
  `nan`/`inf`; um nome estranho num arquivo não impede a interface de atualizar.
- **Python**: `Engine.put_text_layer` confere o tamanho do buffer antes da chamada
  (a ABI não recebe o tamanho); `layer_source` ilegível é tratado como camada comum.

No Windows e no Linux a janela não usa moldura do sistema: `ui/components/title_bar.py`
reúne marca, menus, nome do documento e botões da janela numa faixa, e delega mover e
redimensionar ao sistema (`startSystemMove`/`startSystemResize`). No Windows 11 o
sistema desenha cantos arredondados e a borda; no Windows 10 a janela desenha 1 px.

## Instalador

`alpha-pix.cmd` (`./alpha-pix.sh` no Linux e no macOS) é o launcher de desenvolvimento: recompila o motor e roda as fontes, para
nunca abrir um pacote velho. O usuário final recebe `AlphaPix-Setup-<versão>.exe`, gerado em
`dist/` (ignorada pelo git) por `build-installer.cmd` → `tools/package-installer.ps1`: o pacote
de `package-ui.ps1` vira `payload.zip` (na área externa) e vai dentro de
um executável único do PyInstaller cuja janela é `ui/installer/wizard.py` (barra de título,
tokens e tema grafite/branco do aplicativo; segue o tema do Windows e tem alternância).

- Dois escopos, escolhidos na janela. **Todos os usuários** (padrão): `%ProgramFiles%\Alpha Pix`,
  atalhos comuns (`%ProgramData%` e Área de trabalho pública) e registro em `HKLM`; exige
  administrador. **Só para mim**: `%LOCALAPPDATA%\Programs\Alpha Pix` e `HKCU`, sem administrador.
  Nos dois: menu Iniciar, área de trabalho, associação `.apx` (ProgID `AlphaPix.Projeto`) e
  entrada em "Aplicativos instalados" (`...\Uninstall\AlphaPix`), tudo opcional.
- O executável roda sem elevação (`asInvoker`). Quando a escolha exige administrador, a janela
  abre de novo o instalador pelo UAC (`ShellExecute "runas"`) com as mesmas escolhas e `--auto`;
  a cópia elevada começa direto pelo progresso e nunca pede elevação outra vez. Se o UAC for
  recusado, a janela fica e explica. "Abrir o Alpha Pix agora" numa cópia elevada abre o
  programa pelo Explorer, sem herdar o administrador.
- Ao abrir, o instalador procura uma instalação existente (registro `HKLM`/`HKCU` e pastas
  padrão): oferece **Atualizar** e **Desinstalar…**, e o escopo fica o da instalação encontrada.
- `alphapix-install.json` lista o que foi instalado e o escopo. Atualizar remove só os arquivos
  que a versão nova não traz; desinstalar remove só os listados, atalhos e chaves próprias do
  escopo gravado (a associação só é desfeita se ainda aponta para o Alpha Pix). Arquivos do
  usuário ficam.
- Entradas do pacote são conferidas contra caminhos fora da pasta (zip-slip). O
  desinstalador é uma cópia do instalador; como não pode apagar o próprio executável, na saída
  do processo agenda um `cmd.exe` que tenta apagá-lo a cada segundo (até 60 s) e remove a pasta
  se ficar vazia.
- Linha de comando: `--silent`, `--target`, `--all-users`/`--just-me`, `--uninstall`, `--auto`,
  `--no-start-menu`, `--no-desktop`, `--no-association`, `--no-system`, `--remove-preferences`.
  Silencioso sem `--all-users` instala só para o usuário; com ele, precisa de um prompt elevado.
  O executável não é assinado: o SmartScreen avisa na primeira execução até haver um
  certificado de assinatura de código.
- O script marca o `.exe` gerado com integridade Média (`icacls /setintegritylevel medium`).
  Se a pasta do projeto tiver rótulo de integridade Baixo herdável (sandboxes de ferramentas
  de agente fazem isso), o `.exe` herdaria o rótulo, rodaria em integridade baixa e o
  PyInstaller falharia com "Could not create temporary directory!".

## Fontes e produtos gerados

A árvore do projeto mantém fontes, assets vetoriais, testes, ferramentas,
especificações e licenças. Ambiente Python, build, pacote desktop, ICO/PNG gerados
e capturas ficam na área externa por workspace em `%LOCALAPPDATA%/AlphaPix/workspaces/`.
`ALPHAPIX_WORK_DIR` permite definir outra área de trabalho para testes/builds isolados.
Fora do pacote, cada processo carrega uma cópia própria de `alphapix_native.dll` em
`runtime/` (`ui/native.py`): uma janela aberta ou um teste parado não impede
recompilar o motor. As cópias de processos encerrados são apagadas na abertura seguinte.

`knowledge-base` é preservada como material de pesquisa e não é uma dependência
de importação, compilação, execução ou testes. Não é copiada para o pacote.

## Referências e limites

A separação de documento/operações/motor/UI é compatível com a arquitetura pública
do [PhotoCraft](https://github.com/storytold/photocraft/blob/main/docs/architecture.md).
As decisões visuais seguem convenções correntes de espaço de trabalho de editores
de imagem e a hierarquia tonal dos temas [Dark Modern](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/dark_modern.json)
e [Light Modern](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/light_modern.json)
do VS Code, com marca, tokens e implementação próprios.

As notas de pesquisa em `docs/research/` (fora do controle de versão) registram a
evidência de análise estática, as fontes públicas e os recortes funcionais.
Inspeção de recursos PE não prova o comportamento de um comando nem equivalência
com um produto comercial. Não há promessa de paridade integral ou benchmark
comparativo de desempenho.
