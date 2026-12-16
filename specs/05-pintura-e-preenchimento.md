# 05 — Pintura e preenchimento

## Pincel **[A]**

| Parâmetro | Faixa | Significado |
| --- | --- | --- |
| Tamanho | 1..1000 px | diâmetro da ponta |
| Dureza | 0..100 % | fração do raio com intensidade máxima; o resto decai suavemente até 0 |
| Opacidade | 1..100 % | intensidade máxima que um traço pode atingir |
| Fluxo | 1..100 % | quanto cada carimbo acrescenta |
| Espaçamento | 1..200 % do diâmetro | distância entre carimbos ao longo do traço |

Ângulo, redondeza (ponta elíptica), suavização e pressão da caneta (tamanho e opacidade) estão na
[ficha 18](18-pincel-e-retoque.md); com os padrões (0°, 100 %, 0 %, pressão desligada) o pincel
se comporta exatamente como descrito aqui.

Perfil da ponta (distância normalizada `d` = distância/raio): `1` se `d ≤ dureza`; `0` se `d ≥ 1`;
entre os dois, `1 − smoothstep(t)` com `t = (d − dureza)/(1 − dureza)` e
`smoothstep(t) = 3t² − 2t³` **[P]**. A borda tem sempre pelo menos 1 px de transição (antisserrilhado).

### Acúmulo dentro do traço **[A]**

Cada traço mantém uma cobertura `c` por pixel, começando em 0. A cada carimbo com intensidade
`k = perfil · fluxo`:

```text
c ← c + (opacidade − c) · k
```

Assim `c` nunca passa da opacidade (passar o pincel de novo no mesmo traço não escurece além dela),
mas um novo traço acumula sobre o anterior. O pixel exibido é recalculado a partir dos pixels de
**antes do traço**:

- Pincel/Lápis: `resultado = Normal(antes, cor, alfa = c · seleção)`.
- Borracha: `alfa_resultado = alfa_antes · (1 − c · seleção)`.

### Percurso **[A]**

Os carimbos são postos a cada `espaçamento × tamanho` px (mínimo 1 px) ao longo da linha entre as
posições do mouse; o resto da distância passa para o próximo segmento. Shift+clique traça uma reta
desde o último ponto pintado. Com pressão no tamanho, o passo usa o menor diâmetro do trecho
(ficha 18).

## Lápis **[A]**

Como o pincel, mas ponta binária (dentro/fora do círculo), sem antisserrilhado e com dureza ignorada.

## Balde de tinta **[A]**

Calcula a região parecida (ficha 04) a partir do ponto clicado, intersecta com a seleção e aplica a
cor da frente com a opacidade da barra de opções (modo Normal).

## Degradê **[A]**

- Arrastar define o início e o fim. Tipos: **Linear** (projeção no segmento) e **Radial** (distância
  ao início dividida pelo comprimento).
- Cores: frente → fundo, ou frente → transparente (opção).
- Interpolação linear em RGBA não pré-multiplicado; `t` limitado a 0..1; aplicado com a opacidade e
  ponderado pela seleção.

## Conta-gotas **[A]**

Clique ou arraste: a cor sob o cursor vira a cor da frente (Alt: cor de fundo). Amostra da camada
ativa ou da composição (opção). Pixel totalmente transparente não altera a cor.

## Cores da frente e do fundo **[P]** (convenção da área)

- Padrão: preto na frente, branco no fundo (tecla D). Trocar: tecla X.
- Alt+Backspace preenche a seleção com a cor da frente; Ctrl+Backspace, com a de fundo; Delete
  apaga (torna transparente) a seleção na camada ativa.
