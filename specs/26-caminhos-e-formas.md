# 26 — Caminhos e camadas de forma

Leva 5, parte E, do mapa de lacunas. Formas vetoriais que continuam editáveis: a camada guarda
o caminho e o preenchimento, e os pixels são gerados a partir deles. Idéias públicas: curvas de
Bézier cúbicas, regras de preenchimento não nula e par-ímpar, cobertura por linha de varredura
com subamostras **[P]**; formato, limites, números e regras de interface são decisão própria
**[A]**. Nada vem de código de terceiros.

## Caminho (`src/core/px_path.*`)

| Item | Regra |
| --- | --- |
| Modelo | lista de subcaminhos; cada um aberto ou fechado, com pontos de âncora `(x, y)` e alças de entrada e saída absolutas (`in`, `out`). Alça igual à âncora = canto. Contagem de referências, imutável depois de criado **[A]** |
| Forma serializada | `[regra, n_sub, (fechado, n_pts, n_pts × {x, y, in_x, in_y, out_x, out_y})…]` em `float`; regra 0 = não nula, 1 = par-ímpar. Usada na ABI, no `.opx` e na automação **[A]** |
| Validação | números finitos, `|coord| ≤ PX_LAYER_OFFSET_LIMIT`, até 65 536 pontos e 4 096 subcaminhos, nada sobrando no fim; subcaminho com zero pontos é recusado **[A]** |
| Construtores | retângulo (cantos arredondados por quatro arcos de Bézier, raio limitado a meia aresta), elipse (quatro arcos), polígono e estrela (3–100 lados, recuo 0–99 %, ângulo em graus com 0 = ponta para cima), linha (retângulo da largura dada ao longo do segmento) **[A]** |
| Rasterização | curvas achatadas adaptativamente (um segmento a cada 4 px de comprimento do polígono de controle, 4–256 por curva); cada linha de pixels tem 4 subamostras verticais e cobertura horizontal exata nas bordas; subcaminho aberto fecha implicitamente para preencher; linhas em paralelo (OpenMP) **[P/A]** |
| Transformações | afim `[a, b, c, d, e, f]` aplicada a âncoras e alças (exata para Bézier); projetiva `3 × 3` aplicada do mesmo jeito (exata para afins, aproximação para perspectiva; ponto atrás do horizonte recusa); limites pelo casco das alças **[P]** |
| Desenho | contorno achatado em pares de pontos, só fechando subcaminhos fechados; teste “ponto dentro” pela cobertura do pixel **[A]** |

## Camada de forma

| Item | Regra **[A]** |
| --- | --- |
| Modelo | camada de preenchimento (`PX_LAYER_FILL`) com `PxPath *path` em coordenadas do raster da camada. O preenchimento (cor sólida, degradê ou padrão) é gerado como nas camadas de preenchimento e o alfa é multiplicado pela cobertura do caminho |
| Seleção | a forma não é recortada pela seleção (a camada é vetorial); máscara de camada continua valendo |
| Mover | Mover desloca a camada; o caminho vai junto. Ao soltar, o preenchimento é refeito para a área nova |
| Imagem | cortar, mudar o tamanho da imagem, girar 90°/180° e espelhar transformam o caminho com a camada (mesma matriz dos pixels) |
| Editar | duplo clique abre o diálogo de preenchimento: trocar cor, degradê ou padrão mantém o caminho |
| Rasterizar | Camada › Rasterizar vira camada de pixels comum (solta o caminho) |
| Histórico | criar ou trocar o caminho é um estado; o caminho entra na impressão digital do documento e é compartilhado entre estados (cópia na escrita) |
| Painel | selo “· forma”; dica de duplo clique própria |
| Transformação livre (0.15) | Ctrl+T, Inclinar/Distorcer/Perspectiva e Transformar por valores levam a caixa do caminho (âncoras e alças) aos quatro cantos pela homografia, sem reamostrar pixels; prévia composta pelo motor; um estado “Transformar forma”; os mesmos cantos não gravam nada |
| Ainda não | contorno (traço) da forma — use o estilo Traçado —, formas personalizadas, operações booleanas, demarcadores salvos e máscara vetorial |

## Ferramentas (U)

Retângulo, Elipse, Polígono e Linha formam o grupo Forma (U alterna entre eles).

| Item | Regra **[A]** |
| --- | --- |
| Modo | “Forma” (padrão) cria uma camada de forma acima da ativa, com a cor da frente e a opacidade escolhida na barra; “Pixels” mantém o comportamento antigo (pinta na camada ativa ou numa nova, recortado pela seleção) |
| Retângulo | Cantos (raio, 0–1000 px); Shift = quadrado, Alt = do centro |
| Elipse | Shift = círculo, Alt = do centro |
| Polígono | do centro para fora: a distância é o raio e a direção, a primeira ponta; Lados (3–100) e Estrela (recuo das pontas, 0–99 %); Shift arredonda o ângulo a 15° |
| Linha | Largura; Shift = múltiplos de 45° |
| Barra de opções | Modo, Opacidade e os controles do tipo; “Nova camada” só aparece no modo Pixels |
| Recusas | grupo bloqueado acima recusa com mensagem; forma sem área não grava nada |

## Caneta no modo Forma e Seleção direta (0.15) **[A]**

| Item | Regra |
| --- | --- |
| Caneta (P) | “Modo”: Seleção (como antes) ou Forma. Na Forma, fechar o caminho (clique no 1º ponto, no último ou Enter) cria uma camada de forma com a cor da frente, um subcaminho fechado com as curvas desenhadas; sem área (pontos na mesma reta) não cria nada e avisa. Os modos de seleção somem da barra |
| Seleção direta (A) | no grupo da Caneta. Mostra o contorno e as âncoras da forma ativa; clicar escolhe um ponto (quadrado cheio) e mostra as alças dele |
| Arrastar | âncora com as duas alças (Shift prende no eixo dominante); alça do ponto escolhido — num ponto suave a oposta segue a direção com o próprio comprimento, Alt solta as duas; Alt+arrastar âncora puxa alças simétricas novas; Alt+clique vira canto; dentro da forma move o caminho inteiro; numa forma de outra camada visível a torna ativa |
| Teclas | Delete/Backspace apaga o ponto escolhido (subcaminho que ficaria com um ponto sai; o último trecho não sai: apague a camada); setas movem o ponto 1 px (Shift: 10); Esc solta o ponto. Delete é também o atalho de Apagar seleção: a ferramenta ativa tem a vez antes |
| Histórico | o gesto muda o documento ao vivo e grava um estado ao soltar (“Editar ponto” ou “Mover forma”); clique sem arrastar não grava; Esc no meio do arraste (cancelar) volta ao caminho do clique; camada bloqueada recusa com mensagem |
| Sobreposição | tipos novos: segmentos soltos (6) e marcadores do tamanho da tela (7: quadrado vazio, quadrado cheio, círculo); acima de 8 192 âncoras só o contorno aparece |

## Arquivo, ABI e automação

| Item | Regra |
| --- | --- |
| `.opx` 8 | camada de preenchimento grava `u8 tem_caminho` e, se houver, `u32 n` + `n` `float` (forma serializada). Leitor limita `n` aos bytes restantes e valida como a ABI. Versões anteriores continuam abrindo; o gravador só usa 8 quando há forma |
| ABI 10 | `qx_shape_add(tipo, params, n, cor, nome)` (tipo 0 retângulo `x, y, l, a, raio`; 1 elipse `x, y, l, a`; 2 polígono `cx, cy, raio, lados, estrela 0..1, ângulo`; 3 linha `x0, y0, x1, y1, largura`; 4 caminho serializado; cor RGBA 0..1 ou nulo = cor da frente) devolve o índice ou −1; `qx_layer_path(i, out, cap)` devolve quantos valores tem o caminho em coordenadas do documento (copia se couber); `qx_layer_set_path(i, valores, n)`; `qx_shape_transform(cantos[8])` e `qx_shape_transform_preview(cantos[8])` (composição válida até a próxima prévia; nulo solta). O estado JSON traz `"shape"` por camada e `settings.pen_shape` |
| Python | `Engine.shape_add(kind, params, color=None, name="")`, `layer_path(i)`, `set_layer_path(i, values)`, `layer_path_bounds(i)`, `shape_transform(cantos)`, `shape_transform_preview(cantos)`; `SHAPE_KINDS`, `SHAPE_PARAMS`, `PATH_MAX_VALUES`, `TOOL_SHAPE_POLYGON`, `TOOL_DIRECT_SELECT` |
| Linha de comando | `layer.shape kind=rect|ellipse|polygon|line|path` com `x y width height radius sides star angle points line_width path color opacity name`; `layer.path` e `layer.set_path` com o caminho em JSON; ver ficha 20 |

## Verificação

- `tests/test_path.c`: serialização ida e volta e recusas (não finito, fora do limite, contagens
  erradas, sobra); cobertura de retângulo, elipse, polígono, estrela e linha contra a área
  analítica; regras não nula e par-ímpar; transformações; camada de forma depois de mover,
  cortar, girar, espelhar e mudar o tamanho; `.opx` 8 ida e volta e arquivo truncado;
  histórico, bloqueio e impressão digital.
- `tests/test_path.c` (0.15): projetiva igual à afim quando afim, perspectiva e horizonte; contorno
  aberto e fechado; ponto dentro; caneta no modo Forma (cria; sem área não cria); seleção direta
  (âncora, Shift, Alt puxa e vira canto, alça suave, mover tudo, clique sem estado, setas, Delete,
  bloqueio, desfazer); transformação livre (mesmos cantos, prévia sem mudar o documento, dobrar,
  cantos cruzados, camada que não é forma, bloqueio).
- `tests/test_basic_editing.c`: modo Pixels continua igual; U alterna linha → polígono → retângulo.
- `tests/test_qt_ui.py` (`test_shape_tool_makes_shape_layers`): o gesto cria uma camada de forma
  por estado, a barra muda com o modo, desfazer volta.
- `tests/test_qt_ui.py` (`test_pen_shape_direct_selection_and_transform`): caneta no modo Forma pela
  tela, sobreposições da seleção direta, arrastar ponto, Delete pela tecla, Ctrl+T dobrando a forma.
- `tests/test_cli.py` (`test_shape_layer_command`, `test_shape_path_commands`): `layer.shape` cria e a
  cor aparece no pixel; caminho com furo por `kind=path`; `layer.path`/`layer.set_path` ida e volta.
- Capturas `shapes-*`, `direct-{grafite,branco}-{1280x800,800x500}.png` e `pen-shape-*.png` na área
  de artefatos.
