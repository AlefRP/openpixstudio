# 10 — Roadmap de paridade

Estado: ✅ feito · 🔶 parcial · ⬜ a fazer. Ordem dentro de cada bloco = prioridade sugerida **[A]**.
Cada versão aparece uma vez. Um item entregue depois da versão em que foi planejado fica na
linha original, com a versão da entrega (ex.: ✅ 0.9). Os ⬜ das versões continuam pendentes e
não se repetem em "Próximas versões".

## Versão 0.1

| Área | Item | Estado |
| --- | --- | --- |
| Documento | camadas, opacidade, 27 modos, visibilidade, bloqueio, deslocamento | ✅ |
| Documento | tamanho da imagem/tela, girar, espelhar, cortar | ✅ |
| Seleção | retângulo, elipse, laço, varinha, tudo/desmarcar/inverter, modos de combinação | ✅ |
| Pintura | pincel, lápis, borracha, balde, degradê linear/radial, conta-gotas | ✅ |
| Ajustes | inverter, dessaturar, brilho/contraste, níveis, matiz/saturação, limiar, posterizar, equalizar | ✅ |
| Filtros | gaussiano, caixa, nitidez, ruído, pixelizar, bordas, entalhe | ✅ |
| Histórico | desfazer/refazer/ir para estado, 50 estados, cópia na escrita | ✅ |
| Arquivos | `.opx`, importação via stb, exportação PNG/JPEG/BMP/TGA | ✅ |
| Interface | menus, opções, ferramentas, painéis, abas, zoom, arrastar arquivos | ✅ |

## Versão 0.2

| Área | Item | Estado |
| --- | --- | --- |
| Camadas | máscara de camada, mesclar visíveis, camada de texto reeditável | ✅ |
| Seleção | difusão, expandir, contrair, borda | ✅ |
| Ajustes | curvas, níveis por canal, exposição, vibratilidade, equilíbrio de cores, preto e branco, filtro de fotos, temperatura, mapa de degradê, automáticos | ✅ |
| Filtros | movimento, mediana, passa-alta, brilho difuso, pintura a óleo, vinheta, redemoinho, pinçar, ondas, nuvens, mínimo/máximo, deslocamento | ✅ |
| Retoque | carimbo da camada ativa | ✅ |
| Transformação | escala/rotação/deslocamento por diálogo (máscara acompanha) | ✅ (alças no canvas na 0.3) |
| Arquivos | `.opx` versão 2 | ✅ |

## Versão 0.3

| Área | Item | Estado |
| --- | --- | --- |
| Camadas | grupos (agrupar, desagrupar, mover entre grupos, bloqueio herdado) | ✅ |
| Camadas | camadas de ajuste não destrutivas, com máscara e reedição | ✅ |
| Transformação | prévia no canvas, confirmada num único estado do histórico | ✅ |
| Arquivos | `.opx` versão 3; gravação atômica; leitura de `.phx` antigo | ✅ |
| Robustez | fronteira ABI/JSON validada, limites de posição, regras de camadas verificadas | ✅ |
| Desempenho | região suja para documentos com grupos ou ajustes (composição por região com halo) | ✅ 0.9 |

## Versão 0.4 — leva 1 do mapa de lacunas

| Área | Item | Estado |
| --- | --- | --- |
| Editar | copiar/colar com outros programas, Copiar mesclado, Preencher e Contornar com modo e opacidade | ✅ |
| Seleção | laço poligonal, Reselecionar, Aumentar, Semelhante, Suavizar, Intervalo de cores | ✅ |
| Pintura | degradês angular, refletido e losango; inverter | ✅ |
| Camada/Imagem | alinhar à seleção ou à tela, Aparar, Revelar tudo | ✅ |
| Exibir | grade, grade de pixels, painel Histograma | ✅ |
| Arquivos | TIFF: leitura (RGB/RGBA/cinza, PackBits, LZW, Deflate, preditor) e gravação | ✅ |

## Versão 0.5 — leva 2 do mapa de lacunas

| Área | Item | Estado |
| --- | --- | --- |
| Camadas | máscara de recorte; camadas de preenchimento (cor sólida, degradê) | ✅ |
| Documento | guias com encaixe em guias, grade e bordas; canais alfa (salvar/carregar seleção) | ✅ |
| Pintura | máscara rápida; pintar na máscara de camada (pixels, ajuste, preenchimento) | ✅ |
| Transformação | inclinar, distorcer, perspectiva; transformar seleção | ✅ |
| Arquivos | `.opx` versão 4; recentes, salvar uma cópia, reverter, fechar tudo | ✅ |
| Camadas | seleção múltipla, vínculo, distribuir | ✅ 0.9 (leva 2b) |
| Interface | painéis Canais, Info e Navegador | ✅ 0.9 (leva 2b) |

## Versão 0.6 — leva 3 do mapa de lacunas (pincel e retoque)

| Área | Item | Estado |
| --- | --- | --- |
| Pincel | ponta elíptica (ângulo, redondeza), suavização, pressão da caneta no tamanho e na opacidade | ✅ |
| Retoque | superexposição, subexposição (faixas de tom), esponja (saturar/dessaturar) | ✅ |
| Retoque | desfoque, nitidez e borrar (com pintura com o dedo) | ✅ |
| Recuperação | recuperação para manchas, pincel de recuperação, correção (bordas harmônicas) | ✅ |
| Pincel | dinâmica por inclinação/rotação da caneta | ⬜ |
| Retoque | preenchimento sensível ao conteúdo | ✅ 0.12 |

## Versão 0.7 — leva 3b do mapa de lacunas (ficha 19)

| Área | Item | Estado |
| --- | --- | --- |
| Pincel | pincel do histórico, borracha de fundo, borracha mágica, substituição de cor, simetria | ✅ |
| Pincel | pontas amostradas, carimbo de padrão, predefinições de pincel | ✅ |
| Retoque | olhos vermelhos | ✅ |
| Seleção | laço magnético, seleção rápida | ✅ |
| Pintura | degradê com até 16 paradas (editor de degradê); preencher com padrão | ✅ |
| Camadas | camada de preenchimento de padrão; degradê com paradas na camada | ✅ |
| Arquivos | `.opx` versão 5; amostras `.aco`/`.ase`; cópias para recuperação | ✅ |
| Interface | atalhos editáveis | ⬜ |

## Versão 0.8 — automação e linha de comando (ficha 20)

| Área | Item | Estado |
| --- | --- | --- |
| Automação | `openpixstudio-cli`: `commands`, `describe`, `info`, `convert`, `run`, `batch` | ✅ |
| Automação | servidores `serve` (JSON por linha) e `mcp` (agentes de IA), com pastas autorizadas | ✅ |
| IA | colocar arquivo como camada, pixels de memória como camada, seleção ↔ máscara (ABI 8) | ✅ |
| Arquivos | Arquivo → Colocar imagem… | ✅ |
| Automação | ponte para a janela aberta (`--bridge`) | ✅ 0.9 |
| Automação | ações gravadas (✅ 0.20) e gotas | 🔶 |
| IA | módulo de geração dentro da interface | ⬜ |

## Versão 0.9 — leva 2b do mapa de lacunas (ficha 21) e ponte da CLI

| Área | Item | Estado |
| --- | --- | --- |
| Camadas | escolher várias (Ctrl/Shift+clique), vincular, mover e setas juntas, excluir juntas | ✅ |
| Camadas | alinhar e distribuir as escolhidas | ✅ |
| Arquivos | `.opx` 5 com vínculo de camadas | ✅ |
| Interface | painel Navegador com Info; painel Canais (canal como seleção) | ✅ |
| Automação | `openpixstudio-cli --bridge` (`run`, `serve`, `mcp`) na janela aberta, com opt-in e senha local; ABI 9 | ✅ |

## Versão 0.10 — leva 4 do mapa de lacunas (ficha 22)

| Área | Item | Estado |
| --- | --- | --- |
| Ajustes | Misturador de canais, Cor seletiva, Substituir cor, Sombras/Realces, Tonalização HDR, Cor automática (também como camada de ajuste) | ✅ |
| Desfoque | Média, radial, superfície, inteligente, lente, inclinação-deslocamento, íris | ✅ |
| Nitidez e ruído | Nitidez inteligente, Reduzir ruído, Poeira e riscos, Remover manchas | ✅ |
| Pixelização | Meio-tom em cores, Cristalizar, Faceta, Fragmento, Meia-tinta, Pontilhar | ✅ |
| Distorção | Coordenadas polares, Ondulação, Cisalhamento, Esferizar, Ziguezague | ✅ |
| Renderização | Nuvens por diferença, Fibras, Reflexo de lente, Efeitos de iluminação | ✅ |
| Estilização | Difusão, Extrusão, Ladrilhos, Traçar contorno, Vento | ✅ |
| Outros e vídeo | HSB/HSL, Personalizado (núcleo 5 × 5), Cores NTSC, Desentrelaçar | ✅ |
| Interface | páginas de controles por lista e grade de núcleo no diálogo de efeito | ✅ |
| Arquivos | `.opx` 6 (camada de ajuste com mais de 8 parâmetros) | ✅ |
| Ajustes | Corresponder cor, Deslocar, Desfoque de forma, galeria de desfoque com alfinetes (Consulta de cores: 0.18) | ⬜ |

## Versão 0.11 — leva 5a: estilos de camada (ficha 23)

| Área | Item | Estado |
| --- | --- | --- |
| Efeitos | Sombra projetada e interna, brilho externo e interno, chanfro e relevo (interno, externo, relevo, almofada), cetim, sobreposição de cor e de degradê, traçado (fora, dentro, centro) | ✅ |
| Mesclagem | opacidade do preenchimento, Mesclar por luminosidade (esta camada e a de baixo) | ✅ |
| Composição | duas etapas (de fora, corpo), base de recorte, grupos, região = documento inteiro | ✅ |
| Edição | diálogo com prévia ao vivo, copiar/colar/limpar, rasterizar, mesclar com estilo; selo fx | ✅ |
| Arquivos e automação | `.opx` 7, ABI 10, `layer.style`/`layer.style_clear`/`layer.style_bake` | ✅ |
| Estilos | contorno e textura no chanfro, traçado com degradê/padrão, vários efeitos do mesmo tipo, predefinições de estilo | ⬜ |

## Versão 0.12 — leva 5b/5c: conteúdo e refinar seleção (ficha 24)

| Área | Item | Estado |
| --- | --- | --- |
| Retoque | Preencher sensível ao conteúdo (PatchMatch em pirâmide) | ✅ |
| Transformação | Escala sensível ao conteúdo (costuras), com proteção pela seleção | ✅ |
| Seleção | Refinar seleção: raio da borda pela imagem, suavizar, difusão, contraste, deslocar; quatro vistas; saída em seleção, máscara ou nova camada | ✅ |
| Automação | `edit.content_fill`, `edit.content_scale`, `select.refine` | ✅ |
| Sobra | pincel de refinar, descontaminar cores, área de origem manual no preenchimento, alças de escala na tela | ⬜ |

## Versão 0.13 — leva 5d: Liquefazer (ficha 25)

| Área | Item | Estado |
| --- | --- | --- |
| Deformação | Liquefazer: empurrar, reconstruir, girar (dois sentidos), contrair, inflar; pressão, densidade, Alt inverte | ✅ |
| Interface | janela própria com prévia, zoom e vista móvel, Reconstruir tudo; Filtro › Liquefazer… (Ctrl+Shift+X) | ✅ |
| Automação | `layer.liquify` | ✅ |
| Sobra | desfazer por traço na janela, congelar máscara, alisar, malha visível, fundo com as outras camadas | ⬜ |

## Versão 0.14 — leva 5e: camadas de forma (ficha 26)

| Área | Item | Estado |
| --- | --- | --- |
| Vetores | caminhos de Bézier (não nula e par-ímpar) com cobertura suavizada; camada de forma que segue mover, cortar, girar, espelhar e mudar o tamanho | ✅ |
| Ferramentas | modo Forma/Pixels, Polígono e estrela (lados, recuo), retângulo com cantos arredondados | ✅ |
| Arquivos e automação | `.opx` 8, `qx_shape_add`/`qx_layer_path`/`qx_layer_set_path`, `layer.shape` | ✅ |
| Sobra | transformação livre da forma, edição de pontos, contorno, formas personalizadas, operações booleanas | ⬜ |

## Versão 0.15 — leva 5e: caneta e pontos (ficha 26)

| Área | Item | Estado |
| --- | --- | --- |
| Vetores | Caneta no modo Forma; Seleção direta (A): âncoras, alças, ponto suave/canto, mover, apagar | ✅ |
| Transformação | Ctrl+T, inclinar, distorcer, perspectiva e por valores em camadas de forma, sem reamostrar | ✅ |
| Automação | `layer.shape kind=path`, `layer.path`, `layer.set_path` | ✅ |
| Sobra | demarcadores salvos (painel Demarcadores), contorno de forma, formas personalizadas, booleanas, máscara vetorial | ⬜ |

## Versão 0.16 — leva 5f: texto na tela (ficha 27)

| Área | Item | Estado |
| --- | --- | --- |
| Texto | modo Texto (T): clique escreve na tela, clique no texto edita no lugar, barra de fonte, Ctrl+Enter/Esc | ✅ |
| Sobra | texto de parágrafo, estilos por trecho, kerning e entrelinha, OpenType, texto em caminho e deformado | ⬜ |

## Versão 0.17 — leva 6a: PSD em camadas (ficha 28)

| Área | Item | Estado |
| --- | --- | --- |
| Arquivos | abrir PSD/PSB com camadas, grupos, máscaras, modos, cor sólida e forma vetorial; 16 bits reduzidos a 8; canais alfa | ✅ |
| Arquivos | exportar PSD com camadas e a composta; estilos incorporados; relatório do que ficou de fora | ✅ |
| Sobra | ajustes e efeitos do PSD como camadas editáveis, texto editável, gravar 16 bits | ⬜ |

## Versão 0.18 — leva 6b: consulta de cores (ficha 29)

| Área | Item | Estado |
| --- | --- | --- |
| Ajustes | Consulta de cores: tabelas `.cube` 3D (trilinear) e 1D, domínio, intensidade, seleção, prévia na tela | ✅ |
| Automação | `effect.color_lookup` (também em `run` e `batch`) | ✅ |
| Sobra | camada de ajuste de consulta editável, `.3dl`/`.csp`, exportar LUT a partir de ajustes | ⬜ |

## Versão 0.19 — leva 6c: perfis de cor ICC (ficha 30)

| Área | Item | Estado |
| --- | --- | --- |
| Cor | perfis de matriz e curvas (RGB) e cinza convertidos para sRGB na abertura e ao colocar | ✅ |
| Arquivos | perfil embutido em PNG (`iCCP`), JPEG (APP2), TIFF (34675) e PSD (1039) | ✅ |
| Sobra | perfis de tabela e CMYK, espaço de trabalho além do sRGB, perfil do monitor na tela, gravar perfil | ⬜ |

## Versão 0.20 — leva 7a: ações e lote (ficha 31)

| Área | Item | Estado |
| --- | --- | --- |
| Automação | janela Ações: gravar, reordenar, editar em JSON, importar/exportar, executar no documento | ✅ |
| Automação | Lote: ação em cada imagem de uma pasta, formato e sufixo de saída, motor à parte, relatório | ✅ |
| Sobra | gravar pinceladas e seleções à mão, passos condicionais e pausas, droplets | ⬜ |

## Versão 0.21 — leva 7b: objetos inteligentes (ficha 32)

| Área | Item | Estado |
| --- | --- | --- |
| Camadas | converter em objeto inteligente; transformar, reamostrar, girar e espelhar a partir do original | ✅ |
| Camadas | substituir conteúdo (mesmo lugar e escala), exportar conteúdo, rasterizar | ✅ |
| Arquivos | `.opx` versão 9; PSD grava como pixels | ✅ |
| Automação | `layer.to_smart`, `smart.replace`, `smart.export`; gravação nas ações | ✅ |
| Sobra | editar conteúdo como documento aninhado, objeto vinculado, filtros inteligentes, alças nos cantos girados, pranchetas | ⬜ |

## Versão 0.22 (atual) — desempenho das prévias (plano de melhoria P2-1, P2-2, P2-6)

| Área | Item | Estado |
| --- | --- | --- |
| Efeitos | prévia em blocos de 512 px, só camada ∩ seleção; fatias de 30 ms com a vista primeiro; confirmar termina tudo | ✅ |
| Transformação | moldura da prévia reaproveitada: cada quadro refaz só a área da camada (mais o halo) | ✅ |
| Tela | `qx_pixels_since`: o canvas copia só a área recomposta; documentos com grupos e ajustes sujam só área + halo | ✅ |
| ABI | versão 11: `qx_effect_step`, `qx_pixels_since`, `qx_transform_preview_area` | ✅ |
| Arquivos | PCX, WBMP e PNM/PAM/PFM: leitura e gravação próprias, com RLE, paletas, 1 bit e 8/16/32 bits (ficha 05) | ✅ |
| Arquivos | Radiance HDR, Pixar e Cineon/DPX: leitura e gravação próprias, RGBE/XYZE com RLE novo e antigo, tiles de 8/16 bits e 10/16 bits big/little-endian (ficha 05) | ✅ |

## Próximas versões

| Bloco | Itens |
| --- | --- |
| Transformação | mover o conteúdo da seleção |
| Ajustes | Corresponder cor, Deslocar, consulta de cores como camada de ajuste |
| Seleção | selecionar assunto e céu, seleção de foco |
| Vetores | demarcadores salvos, contorno de forma, formas personalizadas, operações booleanas |
| Cor | 16 e 32 bits por canal, perfis de tabela e espaço de trabalho além do sRGB, perfil do monitor, CMYK, Lab, tons de cinza |
| Arquivos | WebP, OpenEXR, RAW; ajustes e texto editáveis vindos do PSD |
| Desempenho | canvas na GPU, desfoques e composição plana em OpenCL, composição em blocos no CPU e documentos até 20000 px com desenho em blocos (fichas 08, 03 e 33); falta armazenamento esparso em tiles para documentos muito maiores |
| Interface | painéis acopláveis e flutuantes, espaços de trabalho, idioma |
| Plataformas | Linux e macOS (diálogos de arquivo nativos) |
