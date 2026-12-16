# 03 — Composição e modos de mesclagem

Fontes **[P]**: W3C, *Compositing and Blending Level 1* (CR Draft de 21/03/2024), para a
composição e os 16 modos que ela define; *Blend modes* (Wikipedia, revisão de 26/07/2026) e o
*Krita Manual* 5.3, seção Blending Modes, para Luz intensa, Luz linear, Luz pontual, Mistura
rígida, Subtrair e Dividir, que a W3C não define. Notação: `Cb` = cor de baixo
(backdrop), `Cs` = cor da camada (source), valores 0..1 por canal; `αb`, `αs` = alfas.

## Composição de uma camada **[P]**

`αs` = alfa do pixel × opacidade da camada. Para cada pixel, de baixo para cima:

```text
B      = modo(Cb, Cs)                         (cor misturada)
Cs'    = (1 − αb)·Cs + αb·B                   (onde não há fundo, vale a cor pura)
αo     = αs + αb·(1 − αs)
Co     = (αs·Cs' + (1 − αs)·αb·Cb) / αo       (resultado não pré-multiplicado; 0 se αo = 0)
```

A composição começa transparente. A interface mostra transparência sobre um padrão xadrez **[A]**.

## Modos separáveis (por canal) — **[P]** W3C, salvo marcador na linha

| # | Modo (rótulo OpenPix Studio) | Fórmula `B(Cb, Cs)` |
| --- | --- | --- |
| 1 | Normal | `Cs` |
| 2 | Dissolver | Normal, mas cada pixel vira totalmente opaco ou transparente: opaco se `ruído(x,y) < αs` **[A]** (ruído determinístico por posição) |
| 3 | Escurecer | `min(Cb, Cs)` |
| 4 | Multiplicar | `Cb·Cs` |
| 5 | Queimar cor | `Cb = 1 → 1`; `Cs = 0 → 0`; senão `1 − min(1, (1 − Cb)/Cs)` |
| 6 | Queimar linear | `max(0, Cb + Cs − 1)` |
| 7 | Cor mais escura | não separável: escolhe `Cb` ou `Cs` inteiro, o de menor soma R+G+B **[A]** (nenhuma definição pública verificada) |
| 8 | Clarear | `max(Cb, Cs)` |
| 9 | Tela | `Cb + Cs − Cb·Cs` |
| 10 | Esquivar cor | `Cb = 0 → 0`; `Cs = 1 → 1`; senão `min(1, Cb/(1 − Cs))` |
| 11 | Esquivar linear (somar) | `min(1, Cb + Cs)` |
| 12 | Cor mais clara | não separável: o de maior soma R+G+B **[A]** |
| 13 | Sobrepor | `LuzForte(Cs, Cb)` (argumentos trocados) |
| 14 | Luz suave | fórmula W3C: se `Cs ≤ 0,5`: `Cb − (1 − 2Cs)·Cb·(1 − Cb)`; senão `Cb + (2Cs − 1)·(D(Cb) − Cb)`, com `D(x) = ((16x − 12)x + 4)x` se `x ≤ 0,25`, senão `√x` |
| 15 | Luz forte | `Cs ≤ 0,5 → Multiplicar(Cb, 2Cs)`; senão `Tela(Cb, 2Cs − 1)` |
| 16 | Luz intensa | `Cs ≤ 0,5 → QueimarCor(Cb, 2Cs)`; senão `EsquivarCor(Cb, 2(Cs − 0,5))` **[P]** Wikipedia, Krita |
| 17 | Luz linear | `clamp(Cb + 2Cs − 1)` **[P]** Wikipedia, Krita |
| 18 | Luz pontual | `Cs ≤ 0,5 → min(Cb, 2Cs)`; senão `max(Cb, 2Cs − 1)` **[P]** Krita |
| 19 | Mistura rígida | `1` se `Cb + Cs ≥ 1`, senão `0` **[P]** Krita; a igualdade `Cb + Cs = 1` **[A]** |
| 20 | Diferença | `|Cb − Cs|` |
| 21 | Exclusão | `Cb + Cs − 2·Cb·Cs` |
| 22 | Subtrair | `max(0, Cb − Cs)` **[P]** Wikipedia, Krita |
| 23 | Dividir | `Cs = 0 → (Cb > 0 ? 1 : 0)` **[A]**; senão `min(1, Cb/Cs)` **[P]** Wikipedia, Krita |

## Modos não separáveis **[P]** (W3C)

Funções auxiliares: `Lum(C) = 0,3R + 0,59G + 0,11B`; `ClipColor`, `SetLum`, `Sat`, `SetSat` como na
especificação W3C.

| # | Modo | Fórmula |
| --- | --- | --- |
| 24 | Matiz | `SetLum(SetSat(Cs, Sat(Cb)), Lum(Cb))` |
| 25 | Saturação | `SetLum(SetSat(Cb, Sat(Cs)), Lum(Cb))` |
| 26 | Cor | `SetLum(Cs, Lum(Cb))` |
| 27 | Luminosidade | `SetLum(Cb, Lum(Cs))` |

## Identificadores estáveis **[A]**

Gravados no `.opx`: `normal, dissolve, darken, multiply, color-burn, linear-burn, darker-color,
lighten, screen, color-dodge, linear-dodge, lighter-color, overlay, soft-light, hard-light,
vivid-light, linear-light, pin-light, hard-mix, difference, exclusion, subtract, divide, hue,
saturation, color, luminosity`. Identificador desconhecido ao ler → `normal`.

## Grupos na interface **[A]**

Separadores na lista: Normal · Escurecer… · Clarear… · Contraste (Sobrepor…Mistura rígida) ·
Comparação (Diferença…Dividir) · Componentes (Matiz…Luminosidade).

## Composição em blocos **[A]**

Documentos sem estrutura (sem grupos, ajustes ou estilos) compõem por linha, com um
acumulador float por linha. Documentos com estrutura e halo local (`px_composite_halo >= 0`)
são compostos em blocos de 512 × 512 px: cada bloco lê o próprio bloco + halo e o resultado é
idêntico ao da composição inteira (o mesmo contrato do oráculo de região). Isso limita a
memória temporária (`PxRaster` de trabalho) em documentos grandes. Um ajuste não local
(halo < 0, ex.: equalizar ou deslocamentos) continua exigindo o documento inteiro.

## Composição plana na GPU **[A]**

Documentos sem estrutura com região de pelo menos 2 000 000 px podem compor na GPU por
OpenCL (ficha 33): acumulador float4, todos os 27 modos, opacidade, máscara de camada,
Dissolver e deslocamento, com paridade de até 1 nível por canal em relação ao CPU. Sem
GPU, acima do orçamento de VRAM ou fora desse caso, a composição segue no CPU.

## Fontes

- W3C, *Compositing and Blending Level 1*: https://www.w3.org/TR/compositing-1/
- Wikipedia, *Blend modes*: https://en.wikipedia.org/wiki/Blend_modes
- *Krita Manual* 5.3, Blending Modes: https://docs.krita.org/en/reference_manual/blending_modes.html
  (subpáginas `lighten`, `mix` e `arithmetic`)
