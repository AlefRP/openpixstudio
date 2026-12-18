---
description: >-
  Seleção no OpenPix Studio: a seleção é uma máscara de 8 bits, então a borda pode estar meio
  selecionada. Os letreiros, o laço, a varinha, intervalo de cores, modificar, refinar e máscaras.
---

# Seleção

Aqui a seleção não é um contorno. É uma **máscara de 8 bits do tamanho do documento**: 0 é fora,
255 é dentro, e tudo entre os dois está parcialmente selecionado. Esse único fato explica quase
tudo o que vem a seguir.

Toda edição de pixels — pintar, preencher, um degradê, um ajuste, um filtro, excluir, cortar — é
ponderada por essa máscara:

```text
resultado = original + (editado − original) × m ÷ 255
```

Então uma borda difusa não é um truque do desenho; é uma fileira de pixels que estão de verdade
meio selecionados, e toda ferramenta respeita isso. Sem seleção nenhuma, a imagem inteira é
editável, e uma seleção vazia em toda parte conta como sem seleção.

## Combinar

Cada seleção que você faz pode substituir a anterior ou se combinar com ela:

| Modo | Ao começar o gesto | O que você recebe |
| --- | --- | --- |
| Nova | — | `nova` |
| Adicionar | Shift | `max(atual, nova)` |
| Subtrair | Alt | `min(atual, 255 − nova)` |
| Interseção | Shift+Alt | `min(atual, nova)` |

A barra de opções tem os mesmos quatro, e o modificador vence enquanto você arrasta. Todo
comando de seleção aceita o mesmo `mode=replace|add|subtract|intersect`.

## Desenhar uma

| Ferramenta | Gesto | O que faz |
| --- | --- | --- |
| Letreiro retangular | Arrastar | Um retângulo alinhado aos pixels |
| Letreiro elíptico | Arrastar | A elipse inscrita nesse retângulo, borda suavizada a 4×4 amostras por pixel |
| Laço | Desenhar | Um polígono fechado ao soltar |
| Varinha mágica | Clicar | Os pixels parecidos com o que você clicou |

Um clique sem arrastar, no modo Nova, remove a seleção.

```sh
openpixstudio-cli run foto.png --cmd select.ellipse x=100 y=80 width=400 height=300
```

## Escolher por cor

A varinha faz uma pergunta só a cada pixel: para **cada** um dos canais R, G, B e A, a diferença
para a cor que você clicou está dentro da tolerância? A tolerância vai de 0 a 255.

- **Contíguo** fica só com os pixels ligados ao que você clicou, pelos quatro lados. Desligue e
  todo pixel parecido da imagem entra junto.
- **Todas as camadas** amostra a composição em vez da camada ativa.

`select.grow` estende o que você tem para as cores parecidas vizinhas; `select.similar` pega
todas as cores parecidas do documento de uma vez.

**Intervalo de cores** trabalha na imagem inteira em vez de partir de um clique: amostre uma
cor, ou peça os realces, os meios-tons ou as sombras, e ajuste uma difusão de 0 a 200 para dizer
até onde a família vai.

```sh
openpixstudio-cli run foto.png --cmd select.color_range kind=shadows fuzziness=60
```

## Mudar o que você tem

`select.modify` faz as cinco operações clássicas, cada uma com um valor de até 500 px:

| Operação | O que faz |
| --- | --- |
| `feather` | Suaviza a borda ao longo dessa distância |
| `expand`, `contract` | Aumenta ou encolhe a seleção inteira |
| `border` | Fica com uma faixa ao longo da borda e descarta o resto |
| `smooth` | Arredonda os cantos e descarta as pontinhas |

`select.transform` recebe os quatro cantos da seleção, então você escala, gira ou inclina a
seleção sem tocar num pixel.

## Refinar uma borda

`select.refine` é a de cabelo e pelo, onde uma borda dura é simplesmente errada. Ela olha a
imagem dentro de um raio de até 250 px para achar onde a borda está de verdade, e depois aplica
suavização, difusão, contraste e um deslocamento da borda para dentro ou para fora.

O que sai é escolha sua: a seleção de novo, uma **máscara de camada** na camada ativa, ou uma
**camada nova** com o resultado já recortado.

```sh
openpixstudio-cli run foto.opx --cmd select.refine radius=12 feather=2 output=layer_mask
```

Mandar para uma máscara ou para uma camada nova gasta a seleção: depois não há nada selecionado,
e os comandos que precisam de seleção dizem isso em vez de fazer algo surpreendente.

## Guardar uma seleção

A seleção é uma máscara, então ela se grava como uma. `select.save_mask` a escreve como PNG, e
`select.load_mask` a lê de volta — pelos cinzas do arquivo ou pelo alfa dele, invertida se você
pedir, combinando com o que já está selecionado.

Dentro de um documento, a travessia vale dos dois lados: `layer.mask operation=add
mode=from_selection` transforma a seleção em máscara de camada, e `layer.mask
operation=to_selection` transforma uma máscara de camada de volta em seleção. Os canais alfa
guardam por nome as que você quer manter.

## Os comandos curtos

`select.all`, `select.none`, `select.invert` e `select.reselect` não têm ajuste nenhum.
`select.reselect` traz de volta a última seleção que você largou, que é a que salva uma tarde.
