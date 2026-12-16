# OpenPix Studio — especificação funcional

Fichas que descrevem **o que** o OpenPix Studio faz: contratos, fórmulas, formatos e interface. O código em
`src/` é escrito a partir destas fichas, nunca a partir do material em `knowledge-base/`.

## Procedência

Toda regra leva um marcador:

| Marcador | Significado |
| --- | --- |
| **[P]** | conhecimento público: norma, especificação aberta, literatura ou convenção da área (ex.: W3C Compositing and Blending) |
| **[A]** | decisão de projeto do OpenPix Studio (pode mudar sem quebrar compatibilidade com nada externo) |
| **[E]** | fato observado na análise estática em `knowledge-base/`, usado apenas quando necessário para interoperar |

Regras de redação (vêm de `knowledge-base/PROCESSO-CLEAN-ROOM.md`):

1. Nada de código, pseudocódigo ou trecho descompilado de terceiros.
2. Nada de nomes internos, mensagens, ícones ou textos de interface de outro produto. Rótulos e nomes
   em português são escolhas próprias do OpenPix Studio **[A]**.
3. Fórmulas públicas são citadas pela fonte.
4. Um item **[E]** cita a ficha de origem em `knowledge-base/spec/` (identificador e data em que
   o filtro foi concluído em `knowledge-base/spec/FILTRO.md`). Ficha com filtro pendente não pode
   ser usada.

## Índice

| Ficha | Assunto | Código |
| --- | --- | --- |
| [01-arquitetura.md](01-arquitetura.md) | Camadas do sistema, extensão, memória, threads | `src/*/CMakeLists.txt` |
| [02-documento-e-camadas.md](02-documento-e-camadas.md) | Documento, camadas e operações de imagem | `src/core/px_document.*`, `src/editor/edit_ops.*` |
| [03-composicao-e-mesclagem.md](03-composicao-e-mesclagem.md) | Composição e os 27 modos de mesclagem | `src/core/px_blend.*`, `px_composite.*` |
| [04-selecao.md](04-selecao.md) | Máscara de seleção, letreiros, laço e varinha | `src/core/px_mask.*`, `px_fill.*`, `src/editor/tools/` |
| [05-pintura-e-preenchimento.md](05-pintura-e-preenchimento.md) | Pincel, lápis, borracha, balde, degradê e conta-gotas | `src/core/px_paint.*`, `px_fill.*`, `src/editor/tools/` |
| [06-ajustes-e-filtros.md](06-ajustes-e-filtros.md) | Ajustes de cor e filtros, prévia ao vivo | `src/core/fx/`, `src/core/px_effect.*`, `src/editor/preview.*` |
| [07-historico.md](07-historico.md) | Desfazer, refazer e estados | `src/core/px_history.*`, `src/editor/session.*` |
| [08-interface.md](08-interface.md) | Contratos da interface Qt | `ui/`, `src/editor/commands.*` |
| [09-formatos-de-arquivo.md](09-formatos-de-arquivo.md) | Formato de projeto `.opx`, importação e exportação | `src/io/` |
| [10-roadmap.md](10-roadmap.md) | O que falta para a paridade de recursos | — |
| [15-mascara-texto-e-efeitos.md](15-mascara-texto-e-efeitos.md) | Registro de efeitos, máscara de camada, texto reeditável, modificar seleção, `.opx` v2 | `src/core/fx/`, `px_layer_mask.*`, `edit_*` |
| [11-refinamento-visual.md](11-refinamento-visual.md) | Interface Qt, temas e critérios visuais | `ui/components/`, `ui/themes.py`, `assets/brand.svg` |
| [12-transformacao-camada.md](12-transformacao-camada.md) | Escala, rotação e deslocamento atômicos | `src/core/px_transform.*`, `src/editor/edit_transform.*` |
| [14-carimbo.md](14-carimbo.md) | Origem, amostragem alinhada e pintura clonada | `src/core/px_clone.*`, `src/editor/tools/tool_clone.c` |
| [16-interacao-basica.md](16-interacao-basica.md) | Área de transferência do sistema, laço poligonal, seleção por cores, Preencher/Contornar, degradês, alinhar, Aparar/Revelar, grade e histograma | `src/core/px_select.*`, `src/editor/edit_{selection,fill,arrange}.*`, `src/bridge/bridge_edit.c`, `ui/features/basic_editing.py` |
| [18-pincel-e-retoque.md](18-pincel-e-retoque.md) | Ponta elíptica, pressão e suavização; superexposição, subexposição, esponja, desfoque, nitidez, borrar; recuperação para manchas, pincel de recuperação e correção | `src/core/px_paint.*`, `px_heal.*`, `src/editor/tools/tool_{paint,heal,patch}.c`, `ui/components/tool_options.py` |
| [17-camadas-e-documento.md](17-camadas-e-documento.md) | Máscara de recorte, camadas de preenchimento, guias e encaixe, canais alfa, máscara rápida, pintura em máscaras, inclinar/distorcer/perspectiva, `.opx` v4 | `src/editor/edit_{compose,document,transform}.*`, `src/bridge/bridge_document.c`, `ui/features/{layers_compose,guides,channels,file_extras,transform}.py` |
| [19-pinceis-selecao-e-bibliotecas.md](19-pinceis-selecao-e-bibliotecas.md) | Pincel do histórico, borrachas de fundo e mágica, substituição de cor, simetria, pontas amostradas, carimbo de padrão, olhos vermelhos, laço magnético, seleção rápida; degradê com paradas, padrões no preenchimento, `.opx` v5; amostras `.aco`/`.ase`, cópias para recuperação, predefinições de pincel | `src/core/px_{paint,livewire,redeye,select,fill}.*`, `src/io/px_{library,swatch}.*`, `src/editor/editor_library.c`, `src/bridge/bridge_library.c`, `ui/features/{libraries,gradients,swatch_files,recovery,brush_presets}.py` |
| [20-automacao-e-linha-de-comando.md](20-automacao-e-linha-de-comando.md) | Catálogo de comandos sem janela, `openpixstudio-cli` (`commands`, `describe`, `info`, `convert`, `run`, `batch`), servidores `serve` e `mcp` com pastas autorizadas; `--bridge` para a janela aberta; colocar imagem e seleção ↔ máscara para geração por IA | `ui/automation/*`, `ui/cli.py`, `ui/features/control.py`, `src/editor/editor_files.c` (`editor_place_path`), `src/editor/edit_selection.c`, `src/bridge/bridge_document.c` |
| [21-varias-camadas-e-paineis.md](21-varias-camadas-e-paineis.md) | Várias camadas escolhidas (Ctrl/Shift+clique), vínculo, mover/alinhar/distribuir/excluir juntas, `.opx` com vínculo; painéis Navegador/Info e Canais; ABI 9 | `src/editor/edit_multi.*`, `src/editor/tools/tool_move.c`, `src/io/px_opx.c`, `ui/features/{multi_layers,doc_panels}.py`, `ui/components/{navigator,channels_panel}.py` |
| [22-ajustes-e-filtros-leva-4.md](22-ajustes-e-filtros-leva-4.md) | Misturador de canais, Cor seletiva, Substituir cor, Sombras/Realces, Tonalização HDR, Cor automática e 35 filtros (desfoques de lente/superfície/radial/íris, nitidez inteligente, reduzir ruído, pixelização, distorção, renderização, estilização, Personalizado, vídeo); páginas de controles, grade 5 × 5, efeito que lê a seleção, alcance declarado, `.opx` v6 | `src/core/fx/*`, `src/core/px_effect.*`, `src/io/px_opx.c`, `src/bridge/bridge_state.c` (catálogo), `ui/dialogs/effects.py` |
| [23-estilos-de-camada.md](23-estilos-de-camada.md) | Estilos de camada: sombras, brilhos, chanfro e relevo, cetim, sobreposições, traçado, opacidade do preenchimento, Mesclar por luminosidade; composição em duas etapas, base de recorte, grupos, rasterizar; `.opx` v7; ABI 10; diálogo e `layer.style` | `src/core/px_style.*`, `src/core/px_composite.c`, `src/editor/edit_style.*`, `src/bridge/bridge_style.c`, `src/io/px_opx.c`, `ui/dialogs/layer_style.py`, `ui/features/layer_styles.py` |
| [24-conteudo-e-refinar-selecao.md](24-conteudo-e-refinar-selecao.md) | Preencher e escalar sensíveis ao conteúdo (PatchMatch em pirâmide, costuras), refinar seleção (trimapa, cores locais, filtro guiado, suavizar, difusão, contraste, deslocar; vistas e saídas) | `src/core/px_content.*`, `src/core/px_refine.*`, `src/editor/edit_content.*`, `src/editor/edit_refine.*`, `src/bridge/bridge_content.c`, `ui/features/{content_aware,refine_selection}.py` |
| [25-liquefazer.md](25-liquefazer.md) | Liquefazer: campo de deslocamento composto por toque (empurrar, reconstruir, girar nos dois sentidos, contrair, inflar), janela própria com prévia, um estado ao aplicar, `layer.liquify` | `src/core/px_liquify.*`, `src/editor/edit_liquify.*`, `src/bridge/bridge_liquify.c`, `ui/dialogs/liquify.py`, `ui/features/liquify.py` |
| [26-caminhos-e-formas.md](26-caminhos-e-formas.md) | Caminhos de Bézier (forma serializada, não nula e par-ímpar, cobertura suavizada) e camadas de forma: modo Forma das ferramentas e da Caneta, polígono e estrela, cantos arredondados, Seleção direta (pontos e alças), transformação livre de formas, `.opx` 8, `layer.shape`/`layer.path`/`layer.set_path` | `src/core/px_path.*`, `src/editor/edit_shape.*`, `src/editor/tools/tool_{shape,pen,direct}.c`, `src/bridge/bridge_shape.c`, `ui/features/transform.py` |
| [27-texto-na-tela.md](27-texto-na-tela.md) | Texto na tela: modo T, campo na escala da vista, edição no lugar com a composição sem a camada, barra de fonte, um estado ao aplicar | `ui/features/text.py`, `ui/components/canvas.py`, `src/bridge/bridge_layers.c` (`qx_composite_without`) |
| [28-psd-em-camadas.md](28-psd-em-camadas.md) | PSD/PSB em camadas: leitura (RGB/cinza, 8/16 bits, RAW/RLE/ZIP, grupos, máscaras, cor sólida e forma vetorial, canais alfa) e gravação (camadas RLE + composta), relatório do que não teve equivalente, botão PSD no Exportar | `src/io/px_psd.*`, `src/io/px_io.c`, `src/io/px_image.c`, `ui/dialogs/export.py` |
| [29-consulta-de-cores.md](29-consulta-de-cores.md) | Consulta de cores: leitor `.cube` (3D e 1D, domínio, erros com a linha), consulta trilinear, intensidade e seleção, prévia na tela, `effect.color_lookup` | `src/core/px_lut.*`, `src/io/px_io.c`, `src/editor/edit_ops.c`, `src/bridge/bridge_layers.c`, `ui/features/color_lookup.py` |
| [30-perfis-de-cor-icc.md](30-perfis-de-cor-icc.md) | Perfis ICC na abertura: matriz e curvas (RGB) e cinza, `curv`/`para`, PNG/JPEG/TIFF/PSD, conversão para sRGB conferida com o LittleCMS, nota na barra de status | `src/core/px_icc.*`, `src/io/px_image.c`, `src/io/px_tiff.c`, `src/io/px_psd.c` |
| [31-acoes-e-lote.md](31-acoes-e-lote.md) | Ações: gravar comandos, ajustes, filtros e tamanho confirmados na janela; editar em JSON (formato dos roteiros da CLI); executar no documento; Lote numa pasta com motor à parte | `ui/features/actions.py`, `ui/automation/batch.py`, `ui/window.py`, `ui/dialogs/effects.py` |
| [32-objetos-inteligentes.md](32-objetos-inteligentes.md) | Objetos inteligentes: original + quatro cantos, transformar sem perda acumulada, tamanho da imagem/girar/espelhar/cortar, substituir e exportar conteúdo, `.opx` v9 | `src/core/px_smart.*`, `src/editor/edit_smart.*`, `src/editor/edit_transform.c`, `src/io/px_opx.c`, `ui/features/smart_objects.py` |
| [33-gpu.md](33-gpu.md) | Canvas na GPU (`QOpenGLWidget` + QPainter com fallback e blocos para imagens grandes), acelerador opcional em OpenCL 1.2 (desfoques e composição plana de 27 modos), oráculo CPU, orçamento de VRAM e `OPENPIXSTUDIO_GPU_COMPUTE`; `PX_MAX_DIM` 20000 | `ui/components/canvas_gl.py`, `src/core/px_gpu.*`, `src/bridge/bridge_gpu.c`, `src/editor/preview.c`, `src/core/px_composite.c`, `tests/test_gpu_compute.c`, `tests/test_large_canvas.py` |

A arquitetura corrente está em [docs/architecture.md](../docs/architecture.md).
Qt é o único frontend; o motor continua em C11.

### Fontes de análise do acervo

As fichas 01–09 de `knowledge-base/spec/` têm **filtro completo** (fase B concluída em
09–10/12/2026; ver `knowledge-base/spec/FILTRO.md`). O que cada uma alimenta aqui:

- `05-codecs-e-formatos.md` — formatos legados em [09-formatos-de-arquivo.md](09-formatos-de-arquivo.md)
  (PCX, WBMP, PNM/PAM/PFM, Radiance HDR, Pixar e Cineon/DPX implementados).
- `06-filtros-e-efeitos-revisados.md` — origens de `Média`, `Nuvens` e `Cores NTSC` e da
  exportação de LUT (ver [06-ajustes-e-filtros.md](06-ajustes-e-filtros.md)).
- `07-filtros-embutidos-do-host.md` — referência de paridade dos 23 filtros do host
  (filtrada em 10/12/2026: F-0090–F-0119 e F-0180); 21 têm equivalente no catálogo do motor.
- `08-nucleo-de-edicao.md` — modelo de referência para hospedagem de plug-ins e inventário de
  subsistemas (filtrada em 10/12/2026: F-0120–F-0149 e F-0181); a ABI do produto analisado
  não é reproduzida (decisão: filtros e formatos nativos).
- `09-backlog-de-especificacoes.md` — mapa das próximas fichas, alinhado ao
  [roadmap](10-roadmap.md) (filtrada em 10/12/2026: F-0150–F-0179).

O **plano detalhado do que falta** (blocos, algoritmos por item e ordem de levas) está em
[docs/research/plano-implementacao-2026-12-10.md](../docs/research/plano-implementacao-2026-12-10.md).
