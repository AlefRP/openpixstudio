# 24 — Sensível ao conteúdo e refinar seleção

Leva 5, partes B e C, do mapa de lacunas. Três operações que leem a imagem para decidir
o resultado. Algoritmos públicos da literatura **[P]**, escritos do zero; regras de
interface e números são decisão própria **[A]**. Nada vem de código de terceiros.

## Preencher sensível ao conteúdo (Editar)

| Item | Regra |
| --- | --- |
| Entrada | camada ativa de pixels (sem bloqueio, não gerada) e uma seleção. Buraco = pixels com peso de seleção > 0; seleção suave mistura o resultado pelo peso (em alfa não premultiplicado) **[A]** |
| Origem | os pixels fora do buraco numa janela em volta da seleção: margem = maior lado da seleção, entre 48 e 512 px, recortada ao documento; janela de até 4096 × 4096 **[A]** |
| Algoritmo | completação por retalhos em pirâmide **[P]** (Wexler, Shechtman & Irani, 2007), com a busca de vizinhos aproximados do PatchMatch **[P]** (Barnes et al., 2009): retalhos 7 × 7, RGB × alfa e alfa; pirâmide 2× até o buraco caber em ~14 px; no nível mais grosso o buraco fecha de fora para dentro com a média dos vizinhos conhecidos; em cada nível, alternância de PatchMatch (propagação dos vizinhos visitados e busca aleatória em raio que cai pela metade) e voto. O campo de correspondências sobe dobrado para o nível seguinte **[A]** |
| Voto | cada pixel do buraco = média dos retalhos que o cobrem, com peso `exp(−d/(2·média d)) × confiança`; confiança do retalho = média, nos seus pixels, de 1 fora do buraco e 1,3^−distância dentro (os retalhos perto da borda conhecida mandam mais) **[A]** |
| Iterações | nível mais grosso 10 rodadas × 4 passadas de PatchMatch; intermediários 5 × 3; o mais fino 3 × 3 **[A]** |
| Determinismo | sorteio xorshift com semente fixa: o mesmo gesto dá o mesmo resultado (teste) |
| Recusa | sem seleção, sem retalho de origem inteiro (seleção cobrindo tudo), camada bloqueada/gerada/grupo/ajuste — mensagem na barra de status, documento intacto |
| Histórico | um estado, “Preencher sensível ao conteúdo” |

## Escala sensível ao conteúdo (Editar)

| Item | Regra |
| --- | --- |
| Entrada | o retângulo do conteúdo (pixels com alfa > 0) da camada ativa; largura e altura novas de 1 px até o dobro por vez; camada com máscara recusa (aplique ou remova antes) **[A]** |
| Algoritmo | costuras de oito vizinhos de menor energia acumulada (programação dinâmica) **[P]** (Avidan & Shamir, 2007). Energia = `|∂x L| + |∂y L|` com L = luma × alfa + 0,5 × alfa **[A]**. Primeiro a largura, depois a altura (por transposição) |
| Diminuir | tira uma costura por vez, recalculando a energia |
| Aumentar | acha as k costuras que seriam tiradas (coluna original de cada pixel guardada) e duplica cada uma; o pixel novo é a média com o da direita, ponderada pelo alfa **[P]** (mesmo artigo) |
| Proteger a seleção | a seleção (0..255) soma até 10⁷ à energia: um pixel protegido custa mais que uma costura inteira de gradiente máximo; a proteção acompanha os pixels da primeira passada para a segunda **[A]** |
| Posição | o conteúdo novo fica com o mesmo centro; a camada passa a ter exatamente o tamanho do resultado |
| Histórico | um estado, “Escala sensível ao conteúdo” |

## Refinar seleção (Seleção, Ctrl+Alt+R)

| Opção | Faixa | Regra **[A]** salvo indicação |
| --- | --- | --- |
| Raio da borda | 0..250 px | trimapa a partir da seleção: dentro a mais de `raio` da borda = frente certa; fora a mais de `raio` = fundo certo; o resto = faixa. Na faixa, F e B = cores médias da frente e do fundo numa janela de 1,5 × raio + 2; alfa = `((I − B)·(F − B)) / |F − B|²` (o pixel como mistura das duas, ideia das amostragens de cor da literatura de recorte **[P]**); onde F e B quase não diferem vale a seleção original. Depois, filtro guiado em cores **[P]** (He, Sun & Tang, 2010; janela raio/6, ε = 10⁻⁴) limpa o ruído seguindo as bordas da imagem; a faixa se mistura à seleção numa rampa de raio/4 na beirada |
| Suavizar | 0..100 | desfoque gaussiano σ = 0,04 × valor e contraste de valor/2 % (tira o serrilhado sem amolecer) |
| Difusão | 0..250 px | desfoque gaussiano σ = valor/2 |
| Contraste | 0..100 % | `(m − 0,5) / (1 − 0,99·c) + 0,5` |
| Deslocar borda | −100..100 px | para fora: `máx(m, cobertura a até d px da seleção)`; para dentro, o simétrico — transformada de distância exata, preservando a suavidade que houver |
| Guia | camada ativa (cor sobre preto) ou, com “Amostrar todas as camadas”, a composição do documento; grupo ou ajuste ativo usa a composição | |
| Vista | Contorno, Sobreposição (fora sob vermelho 50 %, como a máscara rápida), Sobre preto, Sobre branco — só apresentação: a ponte pinta a imagem da tela, o documento não muda | |
| Saída | Seleção; Máscara de camada (substitui a que houver, depois desmarca); Nova camada com máscara (cópia da camada ativa com a máscara, a original fica oculta, depois desmarca). Camada que não aceita máscara: fica a seleção, com aviso | |
| Prévia | a primeira chamada guarda a seleção de antes; cada mudança refaz o refinamento a partir dela (sem histórico); OK grava um estado “Refinar seleção”; Cancelar devolve a seleção de antes. Fechar ou trocar o documento encerra a prévia | |

## ABI e automação

| Item | Regra |
| --- | --- |
| ABI 10 | `qx_content_fill()`, `qx_content_scale(largura, altura, proteger)`, `qx_layer_content_bounds(índice, out[4])`, `qx_refine_preview(valores[5], amostrar_todas, vista)`, `qx_refine_end(confirmar, saída)`, `qx_selection_refine(valores[5], amostrar_todas, saída)`; valores = raio, suavizar, difusão, contraste, deslocar |
| Python | `Engine.content_fill`, `content_scale`, `layer_content_bounds`, `refine_preview`, `refine_end`, `refine_selection` |
| Linha de comando | `edit.content_fill`, `edit.content_scale width= height= protect_selection=`, `select.refine radius= smooth= feather= contrast= shift= sample_all= output=selection|layer_mask|new_layer` |

## Limites conhecidos

- Preencher pelo conteúdo: sem escolha manual da área de origem, sem adaptação de cor
  ou rotação/escala dos retalhos; estruturas finas atravessando um buraco largo podem
  não se continuar. Tempo cresce com a área da janela.
- Escala pelo conteúdo: até o dobro por vez, sem alças na tela; camada com máscara recusa.
- Refinar seleção: sem pincel de refinar na tela, sem descontaminar cores (pixels
  semitransparentes mantêm a cor do fundo misturada) e sem saída em documento novo.
