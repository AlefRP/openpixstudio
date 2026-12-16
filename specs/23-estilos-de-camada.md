# 23 — Estilos de camada

Leva 5, parte A, do mapa de lacunas. Um estilo é uma **descrição** guardada na camada:
os pixels dela não mudam, a composição desenha os efeitos a partir da forma. Vale para
camadas de pixels, de preenchimento e grupos; camadas de ajuste não têm estilo.
Nada aqui vem de código de terceiros: os efeitos são conhecidos do público em editores
de imagem **[P]** (descrição de uso), as regras de cálculo são decisão própria **[A]**.

## Modelo

| Item | Regra |
| --- | --- |
| Onde fica | `PxLayer.style` (`PxLayerStyle *`, `NULL` = sem estilo). Copiado com a camada (duplicar, histórico); liberado com ela **[A]** |
| Ativo | algum efeito ligado, preenchimento < 1 ou faixas de Mesclar por luminosidade fora do neutro. Estilo inativo equivale a `NULL` (gravar um inativo limpa) **[A]** |
| Efeitos | sombra projetada, sombra interna, brilho externo, brilho interno, chanfro e relevo, cetim, sobreposição de cor, sobreposição de degradê, traçado — um de cada **[A]** |
| Campos de um efeito | ligado, modo, opacidade, cor, cor 2, ângulo (−360..360°), distância (0..1000 px), espalhar/contrair (0..1), tamanho (0..250 px; escala 10..150 % no degradê), variante, profundidade (0,01..10), altitude (0..90°), opacidade 2, modo 2, inverter, suavizar (0..16 px) |
| Cabeçalho | opacidade do preenchimento 0..1; Mesclar por luminosidade: duas faixas (esta camada, camada de baixo) de quatro inteiros 0..255, `preto_de ≤ preto_até` e `branco_de ≤ branco_até` |
| Números | o estilo passa como 189 floats (`PX_STYLE_VALUES` = 9 + 9 × 20) pela ABI e no arquivo; `px_style_from_values` confere tudo (finito, faixa, inteiro onde é escolha) e recusa sem tocar o destino **[A]** |
| Padrões | sombras: Multiplicação 50 %, distância 5, tamanho 5, ângulo 120°; brilhos: Tela 75 %, cor (255, 255, 190); chanfro: luz branca em Tela 75 %, sombra preta em Multiplicação 75 %, profundidade 100 %, altitude 30°; cetim: Multiplicação 50 %, ângulo 19°, distância 11, tamanho 14, invertido; sobreposição de cor: vermelho 100 %; degradê: preto → branco, 90°, escala 100 %; traçado: preto 100 %, 3 px, por fora **[A]** |

## Composição

A forma é `alfa × máscara` da camada (0..1). A área de trabalho é a região composta mais
o **alcance** do estilo, recortada ao retângulo da camada mais o alcance; o resultado de
uma região é igual ao recorte da composição do documento inteiro (teste com folga 1).

| Etapa | Regra **[A]** |
| --- | --- |
| 1. De fora | sombra projetada, brilho externo e a parte de fora do chanfro (variantes Externo, Relevo, Almofada) vão direto sobre o que está abaixo, cada um com o próprio modo, multiplicados pela opacidade da camada. A sombra projetada é recortada pela forma (`× (1 − forma)`), por isso não aparece através de um preenchimento baixo |
| 2. Corpo | começa com a cor dos pixels e alfa relativo = opacidade do preenchimento; por cima, nesta ordem, sobreposição de degradê, de cor, cetim, brilho interno, sombra interna, traçado por dentro, sombra e luz do chanfro (`px_blend_over`, cada um com o seu modo e alfa relativo à forma). Alfa final = relativo × forma |
| Traçado por fora | anel `clamp(tamanho + 0,5 − distância) − forma`, combinado com o corpo como coberturas que se completam (cor ponderada pelos alfas). Centro = metade por dentro, metade por fora |
| Entrada | Mesclar por luminosidade pondera o alfa do corpo pela luma (0,299/0,587/0,114) do corpo e do que está abaixo, com rampa entre `de` e `até`; depois o corpo entra com o modo e a opacidade da camada (Dissolver incluído) |
| Base de recorte | os efeitos de fora vão para o acumulador; as camadas recortadas entram sobre o corpo; o grupo recortado leva o modo e a opacidade da base sem aplicar o estilo de novo |
| Grupo | o estilo vale sobre o grupo composto (achatado); o degradê se alinha ao documento, porque o conteúdo do grupo depende da região composta |
| Alcance | o maior entre os efeitos ligados (sombras e cetim: distância + tamanho; brilhos e traçado: tamanho; chanfro: 1,75 × tamanho + 3 × suavizar + 4) mais 8 px de folga; entra no halo da composição por região |

### Planos

| Plano | Regra **[A]** |
| --- | --- |
| Distância | transformada euclidiana exata em duas passadas 1D (Felzenszwalb & Huttenlocher, 2012 **[P]**) sobre a forma binária (forma ≥ 0,5), limitada ao alcance + 4 |
| Sombra (fora/dentro) | forma espalhada (dilatada) — ou o lado de fora contraído para dentro — por `espalhar × tamanho`, desfocada com σ = tamanho × (1 − espalhar)/3; meia cobertura na borda. Deslocamento oposto à luz: `dx = −d·cos a`, `dy = d·sen a` (amostra bilinear) |
| Brilho (fora/dentro) | cheio na borda, nulo a `tamanho` dela: cresce `tamanho × (1 + espalhar)/2` e desfoca com σ = `tamanho × (1 − espalhar)/6`. Origem Centro usa o complemento |
| Cetim | forma desfocada (σ = tamanho/3), `|f(p − o) − f(p + o)|` com o deslocamento do ângulo e da distância; Inverter usa o complemento |
| Chanfro | altura pela distância: Interno `min(d_dentro/tamanho, 1)`, Externo `1 − min(d_fora/tamanho, 1)`, Relevo meio de cada, Almofada sobe dentro e desce fora; × tamanho × profundidade (negativa “para baixo”); desfocada com σ = suavizar + máx(1, tamanho/4). Normal por diferenças centrais; luz `(cos alt·cos a, −cos alt·sen a, sen alt)`; luz = `(n·l − sen alt)/(1 − sen alt)` ≥ 0, sombra = `(sen alt − n·l)/sen alt` ≥ 0 — superfície plana não muda |
| Degradê | Linear, Radial, Angular, Refletido, Losango, como a ficha de preenchimento; alinhado ao retângulo do conteúdo (alfa > 0) da camada, escala em %; Reverter inverte `t` |

## Editor e histórico

| Operação | Regra |
| --- | --- |
| Gravar estilo | `edit_layer_style_set`: um estado “Estilo de camada” (ou “Limpar estilo de camada” quando o novo é inativo); nada muda → nada grava. Recusa camada de ajuste, bloqueada (inclusive por grupo) e durante arraste ou prévia de efeito, com o motivo na barra de status |
| Prévia | `edit_layer_style_preview` guarda o estilo original na primeira chamada e mostra sem histórico; `edit_layer_style_end(confirmar)`: confirmar grava um estado (se mudou), cancelar restaura. Trocar de documento ou de camada encerra a prévia anterior cancelando |
| Rasterizar | `edit_layer_style_bake` (“Rasterizar estilo de camada”): a camada vira pixels do tamanho do retângulo + alcance (limitado a `PX_MAX_DIM`, recortado à tela + alcance), com o estilo desenhado sobre transparente; a opacidade e o modo continuam na camada. Grupos recusam (mescle antes) |
| Mesclar | mesclar abaixo e mesclar visíveis rasterizam os estilos envolvidos antes; o resultado é o que se via (teste com folga 1) |
| Estrutura | um estilo ativo faz o documento “ter estrutura” (`px_doc_has_structure`): a tela recompõe pelo motor, com o halo do estilo, em vez do atalho de camada única |

## Arquivo `.apx` v7

| Item | Regra |
| --- | --- |
| Versão | 7 só quando alguma camada tem estilo ativo; sem estilo a gravação continua na versão mais antiga possível **[A]** |
| Camada | depois do bloco de composição: `u8` com estilo (0/1); se 1, `u32` com a quantidade de valores (≤ 4096) e os floats. A leitura usa os 189 primeiros, ignora o resto (versões futuras acrescentam no fim) e recusa estilo em camada de ajuste, quantidade insuficiente ou valor fora da faixa |
| Truncado | qualquer corte do arquivo é recusado sem abortar (teste corta a cada 5 bytes) |

## ABI 10 e interface

| Item | Regra |
| --- | --- |
| Funções | `qx_style_value_count`, `qx_layer_style_get(índice, out)` (1 com estilo, 0 sem — `out` recebe os padrões —, −1 camada inexistente; índice −1 devolve só os padrões), `qx_layer_style_set(índice, valores | NULL)`, `qx_layer_style_preview`, `qx_layer_style_end(confirmar)`, `qx_layer_style_bake` |
| Estado | cada camada publica `"style": 0/1` |
| Python | `Engine.layer_style`, `style_defaults`, `set_layer_style`, `preview_layer_style`, `end_layer_style`, `bake_layer_style`; o estilo é um dicionário `{fill_opacity, blend_if, effects: {id: {...}}}` |
| Menu | Camada › Estilo de camada: Opções de estilo…, um item por efeito (abre o diálogo na página dele, já ligado), Copiar estilo, Colar estilo, Limpar estilo, Rasterizar estilo. Menu de contexto do painel: Opções de estilo… e Limpar estilo |
| Diálogo | lista à esquerda (Opções de mesclagem e os efeitos, com liga/desliga), página do efeito no centro, OK/Cancelar/Padrões do efeito/Desligar todos à direita. Mexer num efeito desligado liga ele. Prévia ao vivo, com as mudanças juntadas em 30 ms |
| Painel de camadas | selo “· fx” na camada com estilo |
| Linha de comando | `layer.style` (um efeito por chamada: `effect=… enabled=… mode=… color=#rrggbb …`, mais `fill_opacity`, `blend_if_self`, `blend_if_below`), `layer.style_clear`, `layer.style_bake` (ficha 20) |

## Limites conhecidos

- Contorno do traçado por cor apenas (sem degradê ou padrão no traçado); sem contorno e
  textura no chanfro; sem técnica “cinzel” (a rampa é sempre suave); sem ruído e sem
  “camada recorta sombra” configurável; um efeito de cada tipo.
- Um estilo de grupo alinha o degradê ao documento.
- Rasterizar com Mesclar por luminosidade da camada de baixo usa transparente como “abaixo”.
- O estilo não é escalado ao redimensionar a imagem (os tamanhos ficam em pixels).
