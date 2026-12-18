---
description: >-
  Camadas no OpenPix Studio: pixels, grupos, camadas de ajuste e de preenchimento, máscaras e
  máscaras de recorte, estilos, formas, objetos inteligentes e as regras que o motor aplica.
---

# Camadas e máscaras

Um documento é uma pilha. Cada camada nela é de um de quatro tipos — **pixels**, **grupo**,
**ajuste** ou **preenchimento** — e o que parece ser mais tipos, como texto, forma ou objeto
inteligente, são camadas de pixels que guardaram a origem de onde saíram.

## O que toda camada tem

| Propriedade | O que é |
| --- | --- |
| Nome | Até 64 caracteres |
| Visível | Camada oculta sai inteira da composição |
| Bloqueada | Recusa pintura, filtros, ajustes e movimentação |
| Opacidade | De 0 a 1 |
| Modo de mistura | Um entre 27 |

Os modos são Normal e Dissolver; Escurecer, Multiplicar, Queimar cor, Queimar linear e Cor mais
escura; Clarear, Tela, Esquivar cor, Esquivar linear e Cor mais clara; Sobrepor, Luz suave, Luz
forte, Luz intensa, Luz linear, Luz pontual e Mistura rígida; Diferença, Exclusão, Subtrair e
Dividir; e Matiz, Saturação, Cor e Luminosidade.

```sh
openpixstudio-cli run foto.opx --cmd layer.set index=1 opacity=0.6 blend=multiply
```

!!! note "Os modos vão por id, não pelo nome na tela"

    `layer.set blend=` aceita o id do próprio motor — `multiply`, `soft-light`, `color-burn`,
    com hífen —, que é também o que o arquivo de projeto grava, então significa o mesmo em
    qualquer idioma da interface. O nome que o painel mostra não é valor: `blend=Multiply` é
    recusado, e o erro lista os ids. O `describe layer.set` lista os 27, e o mesmo conjunto
    serve ao `edit.fill`, ao `edit.stroke` e aos dois modos do `layer.style`.

    Repare no hífen — `soft-light`, nunca `soft_light` — porque o modo de mesclagem é um dos
    poucos ids gravados **como texto** dentro do arquivo de projeto, então a grafia é a do
    formato e não pode mudar sem quebrar arquivo já salvo. O id de estilo de camada nunca
    chega ao arquivo (os estilos vão como números), e por isso ele mantém o sublinhado que o
    resto dos comandos usa: `drop_shadow`, `color_overlay`.

## Grupos

Um grupo contém camadas e é ele próprio uma camada: tem opacidade, modo de mistura e máscara
próprios, e ocultá-lo oculta tudo que está dentro. Grupos aninham **até 64 níveis**.

| Comando | O que faz |
| --- | --- |
| `layer.group` | Põe a camada num grupo novo |
| `layer.ungroup` | Desfaz o grupo, mantendo as camadas |
| `layer.move_into_group` | Move uma camada para o grupo que você indicar |
| `layer.move_out_of_group` | Tira de volta, acima do grupo |

Um grupo compõe como uma unidade, e é isso que faz a opacidade dele significar outra coisa que
a opacidade de cada camada lá dentro.

## Máscaras

A máscara esconde parte da camada sem apagar nada: preto esconde, branco mostra, e os cinzas no
meio são parciais. Um comando só cobre a vida inteira de uma máscara.

| Operação | O que faz |
| --- | --- |
| `add` | Dá uma máscara à camada — `reveal_all`, `hide_all` ou `from_selection` |
| `remove` | Joga a máscara fora, sem mexer nos pixels |
| `apply` | Assa a máscara nos pixels e depois a remove |
| `invert` | Troca o que está escondido pelo que está à mostra |
| `enable`, `disable` | Desliga a máscara sem perdê-la |
| `fill` | Preenche com um valor de 0 a 255 |
| `to_selection` | Carrega a máscara de volta como seleção |

```sh
openpixstudio-cli run foto.opx --cmd layer.mask operation=add mode=from_selection
```

## Máscaras de recorte

A camada recortada só aparece onde a camada abaixo tem pixels. É o jeito de pintar ou ajustar
dentro de uma forma sem tocar nela.

As regras valem a leitura, porque elas decidem o que você recebe:

- A base é a **irmã mais próxima abaixo** — no mesmo grupo — que não esteja ela própria
  recortada. Várias recortadas seguidas dividem uma base.
- Grupo, camada de pixels e camada de preenchimento podem ser base. **Camada de ajuste não**:
  as recortadas acima de uma delas se comportam como camadas comuns.
- As recortadas **herdam a opacidade e o modo da base**, e ocultar a base esconde o conjunto.
- Sem irmã abaixo, a camada aparece sem recorte e o comando é recusado.

Mesclar uma recortada sobre a própria base aplica o recorte. Mesclar uma camada comum sobre uma
recortada é recusado, porque a imagem mudaria.

## Camadas de ajuste

A camada de ajuste aplica uma correção a tudo que está abaixo dela, e continua editável. São
24: brilho e contraste, níveis, curvas, exposição, vibração, matiz e saturação, equilíbrio de
cores, preto e branco, filtro de fotos, temperatura, misturador de canais, cor seletiva,
inverter, posterizar, limiar, mapa de degradê, dessaturar, substituir cor, sombras e realces,
tonalização HDR, equalizar, e as três automáticas — tons, contraste e cor.

```sh
openpixstudio-cli run foto.opx --cmd layer.new_adjustment effect=curves
```

Recorte-a para limitá-la a uma camada, ou pinte a máscara dela para limitá-la a uma região.

## Camadas de preenchimento

A camada de preenchimento é uma cor sólida, um degradê ou um padrão, guardada como especificação
em vez de pixels que você tem de refazer. Havendo seleção quando você cria uma, a seleção vira a
máscara dela.

O degradê tem cinco formas — linear, radial, angular, refletido e losango —, ângulo (0° da
esquerda para a direita, 90° de baixo para cima), escala de 10% a 1000%, até 16 paradas de cor e
um interruptor para inverter.

`layer.new_fill` aceita `gradient=linear|radial|angular|reflected|diamond` — ids de novo, e os
mesmos em qualquer idioma: refletido é `reflected` e losango é `diamond`.

A camada de preenchimento tem sempre o tamanho da tela. Para a composição, as miniaturas e as
fusões ela conta como camada de pixels, mas pintura, efeitos, mover e transformar a recusam —
`layer.rasterize` a transforma em camada comum, com os pixels que ela tem agora.

## Estilos de camada

Nove efeitos se prendem a uma camada e mudam quando você quiser: sombra projetada, sombra
interna, brilho externo, brilho interno, chanfro, cetim, sobreposição de cor, sobreposição de
degradê e contorno. Cada um tem modo de mistura, opacidade, cor, ângulo, distância, propagação e
tamanho próprios, e o par de controles **mesclar se** decide que tons da camada e do que está
embaixo participam.

`layer.style_clear` os remove. `layer.style_bake` os grava numa cópia dos pixels, que é o que
exportar para um formato achatado faz de qualquer jeito — e deixa o documento aberto intacto.

## Formas, caminhos e texto

`layer.shape` faz um retângulo, uma elipse, um polígono (de 3 a 100 lados, com ajuste de
estrela), uma linha ou um caminho livre. `layer.path` lê de volta as âncoras e as alças em
coordenadas do documento, e `layer.set_path` as substitui num passo só do histórico.
`layer.text` escreve uma camada de texto com família, corpo, peso, cor e alinhamento.

Todas continuam editáveis até você rasterizá-las.

## Objetos inteligentes

`layer.to_smart` embrulha uma camada para que escalar e girar sempre voltem ao original, em vez
de degradar o que está na tela. `smart.replace` troca o conteúdo por outro arquivo, mantendo a
transformação; `smart.export` grava o original de volta.

## Várias camadas de uma vez

`layer.pick` escolhe um conjunto de camadas por índice e diz qual é a ativa. Com um conjunto
escolhido:

| Comando | O que faz |
| --- | --- |
| `layer.link`, `layer.unlink` | Faz que se movam juntas, ou para com isso |
| `layer.align_picked` | Esquerda, centro horizontal, direita, topo, centro vertical, base |
| `layer.distribute` | Espaça por igual ao longo de uma dessas seis |
| `layer.delete_picked` | Exclui todas num passo só do histórico |

`layer.align` faz o mesmo para uma camada contra a seleção, ou contra o documento quando não há
seleção.

## Mover e transformar

`layer.transform` escala de 0,001× a 100×, gira até uma volta inteira para qualquer lado e
desloca até 80000 px. `layer.transform_quad` recebe os quatro cantos, que é como se consegue uma
distorção ou uma perspectiva. `layer.liquify` empurra os pixels com um pincel — empurrar,
reconstruir, girar para os dois lados, franzir ou inflar.

Enquanto a transformação está viva, o motor continua lendo a camada como ela era e só grava
pixels quando você confirma — então mexer nas alças uma dúzia de vezes não custa nada à imagem.
Confirmada, os pixels são os pixels: é o objeto inteligente acima que guarda o original para a
próxima vez.
