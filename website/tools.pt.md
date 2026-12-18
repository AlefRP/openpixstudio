# Ferramentas

A caixa de ferramentas desce pelo lado esquerdo da janela. Pressione uma letra para escolher
uma ferramenta, e pressione de novo para passar pelas que dividem aquela letra; o que estiver
na sua mão se configura na barra de opções, sob a barra de título.

## Selecionar e mover

O que está selecionado é o que a próxima operação alcança. A seleção sobrevive à troca de
ferramenta, e Ctrl+D a desfaz.

| Tecla | Ferramenta | O que faz |
| --- | --- | --- |
| `V` | **Mover** | Arraste para mover a camada ativa. Setas: 1 px (Shift: 10 px). |
| `M` | **Letreiro retangular** | Shift: adicionar | Alt: subtrair | Shift+Alt: interseção |
| `M` | **Letreiro elíptico** | Shift: adicionar | Alt: subtrair | Shift+Alt: interseção |
| `L` | **Laço** | Desenhe o contorno com o mouse; ao soltar, a forma se fecha. |
| `L` | **Laço poligonal** | Clique cria vértices. Enter ou clique duplo fecha; Esc cancela; Backspace volta um. |
| `L` | **Laço magnético** | Clique e contorne: o laço segue as bordas. Enter fecha; Esc cancela; Backspace volta. |
| `W` | **Seleção rápida** | Pinte sobre a área: a seleção cresce até as bordas. Alt subtrai. |
| `W` | **Varinha mágica** | Clique para selecionar as cores parecidas. |
| `C` | **Corte** | Arraste a área a manter. Enter aplica, Esc cancela. |

## Pintar e preencher

Estas trabalham na camada ativa, dentro da seleção quando existe uma. A barra de opções define
a ponta, a opacidade e a mistura.

| Tecla | Ferramenta | O que faz |
| --- | --- | --- |
| `B` | **Pincel** | Shift+clique: reta desde o último ponto. [ e ] mudam o tamanho. |
| `B` | **Lápis** | Ponta sem suavização, ideal para pixel art. |
| `B` | **Substituição de cor** | Troca matiz e saturação das cores parecidas pela cor da frente. |
| `E` | **Borracha** | Apaga para transparente. [ e ] mudam o tamanho. |
| `E` | **Borracha de fundo** | Apaga só as cores parecidas com a do centro da ponta. |
| `E` | **Borracha mágica** | Clique para apagar as cores parecidas com a clicada. |
| `G` | **Balde de tinta** | Clique para preencher a área parecida com a cor da frente. |
| `G` | **Degradê** | Arraste do início ao fim do degradê. |

## Retocar

Todas leem pixels de um lugar e escrevem em outro, então todas querem uma origem: um ponto
amostrado, uma seleção ou um estado do histórico.

| Tecla | Ferramenta | O que faz |
| --- | --- | --- |
| `J` | **Recuperação para manchas** | Pinte sobre a imperfeição; ao soltar, ela some com a textura em volta. |
| `J` | **Pincel de recuperação** | Alt+clique define a origem; a amostra assume os tons da área. |
| `J` | **Correção** | Selecione a área a corrigir e arraste a seleção até uma área boa. |
| `J` | **Olhos vermelhos** | Clique no olho ou arraste um retângulo em volta dele. |
| `S` | **Carimbo** | Alt+clique define a origem; arraste para clonar na camada ativa. |
| `S` | **Carimbo de padrão** | Pinta com o padrão escolhido (Editar › Definir padrão). |
| `Y` | **Pincel do histórico** | Pinta com os pixels do estado de origem marcado no painel Histórico. |

## Foco e tom

Pincéis que mudam o que já está lá em vez de depositar cor. Use intensidade baixa e construa o
efeito em passadas.

| Tecla | Ferramenta | O que faz |
| --- | --- | --- |
| `R` | **Desfoque** | Suaviza por onde passa; passar de novo desfoca mais. |
| `R` | **Nitidez** | Realça detalhes por onde passa; use pouca intensidade. |
| `R` | **Borrar** | Arrasta a cor como um dedo na tinta fresca. |
| `O` | **Superexposição** | Clareia por onde passa. Faixa e exposição na barra de opções. |
| `O` | **Subexposição** | Escurece por onde passa. Faixa e exposição na barra de opções. |
| `O` | **Esponja** | Satura ou dessatura por onde passa. |

## Formas e traçados

As formas saem na cor da frente, na camada ativa. A caneta desenha um traçado, e a seleção
direta o remodela depois.

| Tecla | Ferramenta | O que faz |
| --- | --- | --- |
| `U` | **Retângulo** | Shift: quadrado | Alt: a partir do centro |
| `U` | **Elipse** | Shift: círculo | Alt: a partir do centro |
| `U` | **Linha** | Shift: ângulos de 45° | largura na barra de opções |
| `U` | **Polígono** | Arraste do centro para fora | Shift: ângulos de 15° | lados e estrela na barra |
| `P` | **Caneta** | Clique: canto | arraste: curva | Enter ou clique no 1º ponto fecha | Esc cancela |
| `A` | **Seleção direta** | Arraste pontos e alças da forma | Alt: alças soltas | Delete apaga o ponto |

## Olhar de perto

Nenhuma delas muda um pixel: mudam para onde você está olhando, ou qual cor está na sua mão.

| Tecla | Ferramenta | O que faz |
| --- | --- | --- |
| `I` | **Conta-gotas** | Clique: cor da frente | Alt+clique: cor de fundo. |
| `H` | **Mão** | Arraste para mover a vista. Atalho temporário: segure Espaço. |
| `Z` | **Zoom** | Clique aproxima | Alt+clique afasta | roda do mouse em qualquer ferramenta. |

## Teclas que não são ferramentas

**Espaço** move a vista enquanto estiver pressionado, **X** troca a cor da frente pela de
fundo, **D** devolve o preto e o branco padrão, **T** começa uma caixa de texto e
**Ctrl+Shift+P** abre a paleta de comandos. A lista completa está na página de [atalhos de
teclado](shortcuts.md).

Cada uma delas também é um comando, então o mesmo trabalho se faz sem a janela: veja a [linha
de comando](cli.md).
