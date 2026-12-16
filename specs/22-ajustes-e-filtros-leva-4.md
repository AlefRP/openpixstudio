# 22 — Ajustes e filtros da leva 4

Complementa a [ficha 06](06-ajustes-e-filtros.md) e o registro de efeitos da
[ficha 15](15-mascara-texto-e-efeitos.md). Tudo entra pelo registro (`src/core/fx/`,
`PxEffectInfo`): a interface monta menus, diálogo e painel de ajustes pelo catálogo.
Valem as regras gerais da ficha 06: camada ativa, ponderação pela seleção, prévia ao vivo,
OK grava um estado, Cancelar restaura; RGBA8 com alfa não premultiplicado e alfa preservado,
salvo indicação. Nenhum algoritmo vem de código de terceiros; quando a regra é pública a
fonte é a literatura citada **[P]**, o resto é decisão própria **[A]**.

## Infraestrutura

| Item | Regra |
| --- | --- |
| Parâmetros por efeito | até 40 (`PX_FX_MAX_PARAMS`) **[A]** |
| Páginas de controles | `PxEffectInfo.when[i] = "id=valor"`: o controle do parâmetro `i` só aparece quando a lista `id` vale `valor` (ex.: canal de saída do misturador) **[A]**; o valor continua guardado e vale na conta. O catálogo da ponte publica `when` em cada parâmetro |
| Grade de núcleo | `PxEffectInfo.layout = PX_FX_LAYOUT_KERNEL5` (no catálogo, `"layout": "kernel5"`): os 25 primeiros parâmetros são uma grade 5 × 5 de caixas numéricas **[A]** |
| Efeito que lê a seleção | `PxEffectInfo.run_weighted` recebe os pesos da seleção na camada (0..255, `NULL` sem seleção); o resultado ainda é misturado pela seleção como nos demais **[A]** |
| Grupo novo | Vídeo, depois de Outros **[A]** |
| Projeto `.apx` v6 | a camada de ajuste grava `u32` com a quantidade de valores e os valores; versões 3–5 gravam 8. Só é usada quando algum ajuste tem mais de 8 parâmetros (a gravação continua na versão mais antiga possível) **[A]** |
| Alcance | todo efeito declara o alcance espacial (`px_effect_reach`): 0 = pontual, `n` = vizinhança, −1 = global ou ancorado em posição. Um teste confere que aplicar num recorte com folga `n` dá o mesmo miolo que aplicar na imagem inteira **[A]** |

## Ajustes (Imagem → Ajustes e painel Ajustes)

| Ajuste | Parâmetros | Regra |
| --- | --- | --- |
| Misturador de canais | página Saída (Vermelho, Verde, Azul, Cinza); em cada página Vermelho, Verde, Azul −200..200 % e Constante −200..200 %; Monocromático | `saída = Σ fonte·%/100 + constante/100` com canais em 0..1 **[P]** (Adobe, “Channel Mixer”). Padrão: identidade; página Cinza 40/40/20. Monocromático usa a linha Cinza nos três canais **[A]**. Alcance 0 |
| Cor seletiva | página Cores (Vermelhos, Amarelos, Verdes, Cianos, Azuis, Magentas, Brancos, Neutros, Pretos); em cada uma Ciano, Magenta, Amarelo, Preto −100..100 %; Método relativo/absoluto | pesos por faixa **[A]**: primárias `máx − meio` quando o canal é o maior; secundárias `meio − mín` quando os dois canais são os maiores; Brancos `2·(mín − 0,5)⁺`; Pretos `2·(0,5 − máx)⁺`; Neutros `1 − |máx − 0,5| − |mín − 0,5|` (≥ 0). Em CMY (`c = 1 − r`…): `Δ = Σ peso·ajuste`; relativo `c += Δ·c`, absoluto `c += Δ`; Preto altera os três por `Δk·(1 − máx)` (relativo) ou `Δk`. Zero em tudo = identidade. Alcance 0 |
| Substituir cor | cor; tolerância 0..200; matiz −180..180°; saturação e luminosidade −100..100 | peso `p = 1 − d/tolerância` (≥ 0), `d` = distância RGB em níveis / √3 **[A]**; aplica Matiz/Saturação (ficha 06) e mistura por `p`. Alcance 0 |
| Sombras/Realces | sombras: quantidade 0..100 %, tons 0..100 %, raio 0..250 px; realces: idem; correção de cor −100..100; contraste dos meios-tons −100..100 | média local da luma `m = gauss(L, raio)`. Sombras: `w = (1 − m/t)⁺²` com `t = tons/100`, `L' = L + q·w·(1 − L)·0,8`. Realces: simétrico (escurece). A cor acompanha a razão `L'/L`, com saturação escalada por `1 + correção/100` onde houve mudança; contraste dos meios-tons é uma curva S em torno de 0,5 **[A]**. Quantidades zero = identidade. Alcance do maior raio |
| Tonalização HDR | raio 1..500 px; intensidade 0,1..4; gama 0,1..2; exposição −5..5; detalhe −100..300 %; vibratilidade e saturação −100..100 | separação base/detalhe em log da luma **[P]** (Durand & Dorsey, 2002, com filtro gaussiano no lugar do bilateral **[A]**): `b = gauss(log L)`, `log L' = ln 0,5 + (b − ln 0,5)/(1 + intensidade) + (log L − b)·(1 + detalhe/100) + exposição·ln 2` (a base é comprimida em torno do cinza médio), depois `L'^(1/gama)` e a cor pela razão; Vibratilidade/Saturação da ficha 06. Alcance do raio |
| Cor automática | — | por canal, estica entre os pontos que descartam 0,1 % de cada ponta (como Tons automáticos) e acerta um gama por canal para que a média dos pixels quase neutros (saturação < 0,2, luma 0,2..0,8) fique cinza **[A]**. Global |

## Filtros

| Filtro | Grupo | Parâmetros | Regra |
| --- | --- | --- | --- |
| Média | Desfoque | — | preenche com a cor média dos pixels selecionados (peso > 127; sem seleção, a camada toda), média de RGB ponderada pelo alfa; o alfa de cada pixel é preservado **[A]**. Global |
| Desfoque radial | Desfoque | quantidade 1..100; método Giro/Zoom; centro x/y 0..100 % | média de amostras bilineares ao longo do arco (giro: `quantidade` graus no total) ou do raio até o centro (zoom: escala de 1 a `1 − quantidade/200`); amostras proporcionais ao comprimento do caminho, até 96 **[A]**. Ancorado |
| Desfoque de superfície | Desfoque | raio 1..100; limiar 2..255 | bilateral por partes lineares **[P]** (Durand & Dorsey, 2002): peso de faixa em tenda `(1 − |Δ|/(2,5·limiar))⁺`, janela quadrada; faixas a cada `limiar/2` níveis (no mínimo 8) e interpolação linear entre elas. Alcance = raio |
| Desfoque inteligente | Desfoque | raio 1..50; limiar 1..100; modo Normal/Só bordas/Bordas sobrepostas | Normal: o mesmo bilateral com peso de faixa em degrau (`|Δ| < limiar`); bordas = pixel que difere de um vizinho de 4 em pelo menos `limiar` níveis num canal, marcado só no lado mais claro (linhas brancas de 1 px sobre preto ou sobre a imagem) **[A]**. Alcance = raio |
| Desfoque de lente | Desfoque | raio 0..100; abertura Triângulo…Octógono/Círculo; rotação; brilho dos realces 0..100; limiar dos realces 0..255 | convolução com núcleo plano no formato da abertura, somada linha a linha com somas acumuladas **[A]**; pixels com luma ≥ limiar são multiplicados por `1 + 4·brilho/100` antes (permite > 1) e o resultado é limitado **[A]**. Alcance = raio + 1 |
| Inclinação-deslocamento | Desfoque | desfoque 0..100 px; centro 0..100 %; ângulo; faixa nítida 0..100 %; transição 0..100 % | raio por pixel conforme a distância à linha de foco; mistura entre a imagem e três desfoques gaussianos (σ/4, σ/2, σ) **[A]**. Ancorado |
| Desfoque de íris | Desfoque | desfoque 0..100 px; centro x/y; raio x/y 1..100 %; transição | idem com distância elíptica ao centro **[A]**. Ancorado |
| Nitidez inteligente | Nitidez | quantidade 1..500 %; raio 0,1..64; redução de ruído 0..100 %; remover Gaussiano/Lente; atenuar sombras e realces 0..100 % | detalhe `d = v − f(v)` com `f` gaussiano ou disco; corte suave dos `|d|` abaixo de `ruído·0,1` **[A]**; `v' = v + quantidade·d·(1 − atenuação)` com a atenuação crescendo para luma < 0,25 e > 0,75 **[A]**. Alcance do raio |
| Reduzir ruído | Ruído | intensidade 0..10; preservar detalhes 0..100 %; ruído de cor 0..100 %; nitidez 0..100 % | luma: desfoque de superfície (raio 2, limiar `intensidade·6·(1 − preservar/100) + 2`); crominância (YCbCr **[P]**): desfoque gaussiano σ `= ruído de cor/20`; depois máscara de nitidez raio 1 **[A]**. Alcance finito |
| Poeira e riscos | Ruído | raio 1..50; limiar 0..255 | mediana por canal (Huang **[P]**) só onde `|v − mediana| > limiar` **[A]**. Alcance = raio |
| Remover manchas | Ruído | — | desfoque de superfície raio 2, limiar 20 **[A]**. Alcance 2 |
| Meio-tom em cores | Pixelização | raio máximo 4..127; ângulo dos canais 1, 2 e 3 | por canal, grade girada de célula `2·raio`; ponto de área proporcional ao valor médio da célula (raio cheio = meia diagonal + ½ px, para o branco cobrir a célula), com borda suavizada **[P]** (retícula clássica) **[A]** nos detalhes. Ancorado |
| Cristalizar | Pixelização | célula 3..300 | Voronoi **[P]** de sementes sorteadas por célula de grade; cada região recebe a média (alfa pré-multiplicado) **[A]**. Ancorado |
| Faceta | Pixelização | — | filtro de Kuwahara **[P]** raio 2. Alcance 2 |
| Fragmento | Pixelização | — | média de quatro cópias deslocadas ±4 px nas diagonais **[A]**. Alcance 4 |
| Meia-tinta | Pixelização | tipo: pontos finos, médios, granulados, grossos; linhas curtas, médias, longas; traços curtos, médios, longos | por canal, limiar aleatório por posição com escala/alongamento do tipo; canal vira 0 ou 255 **[A]**. Ancorado |
| Pontilhar | Pixelização | célula 3..300 | pontos circulares nas sementes de Voronoi com a cor amostrada; o resto recebe a cor de fundo **[A]**. Ancorado |
| Coordenadas polares | Distorção | Retangular para polar / Polar para retangular | mapeamento polar ↔ cartesiano em torno do centro **[P]**. Ancorado |
| Ondulação | Distorção | quantidade −999..999; tamanho Pequena/Média/Grande | deslocamento senoidal cruzado (x por y e y por x), comprimento de onda 8/16/32 px, amplitude `quantidade/100 · λ/4` **[A]**. Ancorado |
| Cisalhamento | Distorção | curvatura −100..100; áreas indefinidas Dar a volta/Repetir borda | deslocamento horizontal parabólico por linha: `dx = c·w/2·(1 − (2y/h − 1)²)` **[A]**. Ancorado |
| Esferizar | Distorção | quantidade −100..100; modo Normal/Só horizontal/Só vertical | no círculo (ou faixa) inscrito: raio de origem `r + q·((2/π)·asen r − r)` (q > 0) ou `r + |q|·(sen(rπ/2) − r)` (q < 0) **[P]** (projeção de hemisfério) **[A]**. Ancorado |
| Ziguezague | Distorção | quantidade −100..100; ondas 0..20; estilo Em volta do centro/Para fora do centro/Ondas de lago | giro (em volta), deslocamento radial (para fora) ou os dois (lago), em `sen(r·ondas·π)`, decaindo até a borda **[A]**. Ancorado |
| Nuvens por diferença | Renderização | escala, detalhe, variação | as nuvens da ficha 06 combinadas por diferença com a camada **[P]** (modo Diferença). Ancorado |
| Fibras | Renderização | variação 1..64; intensidade 1..64 | ruído de valor alongado na vertical (`intensidade`) com frequência horizontal `variação`, entre as cores de frente e de fundo **[A]**. Ancorado |
| Reflexo de lente | Renderização | brilho 10..300 %; centro x/y; lente 50–300 mm zoom/35 mm/105 mm/cinema | brilho central, anel, raios e reflexos secundários sobre a reta até o centro da imagem, somados em modo Tela **[A]**. Ancorado |
| Efeitos de iluminação | Renderização | tipo Ponto/Holofote/Infinita; x, y; intensidade −100..100; foco 1..100 %; ângulo; ambiente −100..100; relevo 0..100; cor da luz | normal da luma (gradiente × relevo); difusa de Lambert **[P]**; ponto com atenuação pelo foco, holofote com cone pelo ângulo, infinita só pela direção; `v' = v·(ambiente + difusa·cor)` **[A]**. Ancorado |
| Difusão | Estilização | modo Normal/Só escurecer/Só clarear/Anisotrópico | cada pixel troca por um vizinho sorteado por posição (raio 1); escurecer/clarear só se o vizinho for mais escuro/claro; anisotrópico escolhe o vizinho de menor diferença **[A]**. Ancorado |
| Extrusão | Estilização | tipo Blocos/Pirâmides; tamanho 2..255; profundidade 1..255; Aleatória/Por nível; frentes sólidas | células da grade viram blocos ou pirâmides projetados a partir do centro da imagem, desenhados do fundo para a frente, laterais sombreadas **[A]**. Ancorado |
| Ladrilhos | Estilização | ladrilhos 1..99; deslocamento máximo 1..99 %; fundo: cor de fundo/cor de frente/imagem invertida/imagem/transparente | ladrilhos quadrados deslocados por sorteio sobre o fundo escolhido **[A]**. Ancorado |
| Traçar contorno | Estilização | nível 0..255; borda Inferior/Superior | por canal: 0 onde o pixel está do lado escolhido do nível e algum vizinho de 4 está do outro; 255 no resto **[A]**. Alcance 1 |
| Vento | Estilização | método Vento/Rajada/Escalonado; direção Da direita/Da esquerda | rastros a partir dos pixels mais claros que o vizinho a favor do vento, com comprimento sorteado por linha e trecho de 8 px (até 16/48/8 px), decaimento linear (Escalonado: sem decaimento) e mistura que só clareia **[A]**. Ancorado |
| HSB/HSL | Outros | RGB→HSB, RGB→HSL, HSB→RGB, HSL→RGB | H, S e B/L gravados nos canais R, G e B **[P]** (Smith/Foley). Alcance 0 |
| Personalizado | Outros | núcleo 5 × 5 −999..999; escala 1..9999; deslocamento −9999..9999 | `v' = Σ k·v / escala + deslocamento/255`, borda repetida **[P]** (convolução). Padrão: identidade. Alcance 2 |
| Cores NTSC | Vídeo | — | em YIQ **[P]**, a crominância `C = √(I² + Q²)` é reduzida para que `Y + C ≤ 1,2` e `Y − C ≥ −0,2` **[A]** |
| Desentrelaçar | Vídeo | eliminar linhas ímpares/pares; criar por duplicação/interpolação | linhas ímpares = índices 1, 3, … contando do 0; a linha eliminada vira a de cima (duplicação) ou a média das vizinhas, ponderada pelo alfa (interpolação) **[A]**. Ancorado |

## Fora desta leva

Corresponder cor (precisa escolher outra imagem ou camada como origem), Consulta de cores
(entregue na 0.18, ficha 29), Deslocar (mapa externo),
Desfoque de forma (formas personalizadas), galeria de desfoque com alfinetes no canvas,
pincel misturador, substituição de cor por pincel e preenchimento sensível ao conteúdo (leva 5).
