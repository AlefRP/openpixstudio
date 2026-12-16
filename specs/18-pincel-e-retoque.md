# 18 — Ponta, pressão e ferramentas de retoque (leva 3)

Ponta elíptica, pressão da caneta e suavização no motor de pincel compartilhado; superexposição,
subexposição, esponja, desfoque, nitidez e borrar; pincel de recuperação, recuperação para manchas
e correção. Todas as ferramentas novas reutilizam `px_paint` (ficha 05) e o registro de ferramentas.

**Procedência.** Esta ficha usa só conhecimento público **[P]** e decisões próprias **[A]**; não há
item **[E]**. Nenhum material de `knowledge-base/` (fichas brutas, descompilação, código recuperado
ou documentação gerada) foi usado nesta leva. Fontes públicas:

- P. Pérez, M. Gangnet, A. Blake, *Poisson Image Editing*, ACM SIGGRAPH 2003 — recomposição com
  bordas harmônicas (correção sem costura).
- Luma Rec. 601: `Y = 0,299 R + 0,587 G + 0,114 B` (ITU-R BT.601).
- `smoothstep(t) = 3t² − 2t³` (já usada na ficha 05).
- Sobre-relaxação sucessiva (SOR) e o parâmetro ótimo `ω = 2/(1 + sen(π/n))` para a equação de
  Laplace numa grade de lado `n` — literatura clássica de métodos numéricos.
- Transformada de distância "xadrez" em duas passadas (Rosenfeld e Pfaltz, 1966).
- Convenção da área de editores de imagem: grupos de ferramentas que dividem um atalho e Alt+clique
  para escolher a origem de uma ferramenta de amostragem.

## Ponta e dinâmica **[A]**

Novos campos do pincel (`PxBrush`), valendo para pincel, lápis, borracha, carimbo, máscara e todas
as ferramentas de retoque. Cada ferramenta guarda a própria ponta.

| Parâmetro | Faixa | Padrão | Significado |
| --- | --- | --- | --- |
| Ângulo | −180..180° | 0 | rotação da elipse; positivo gira no sentido anti-horário na tela |
| Redondeza | 1..100 % | 100 % | eixo menor ÷ eixo maior |
| Suavização | 0..100 % | 0 | atraso da ponta em relação ao ponteiro |
| Pressão controla o tamanho | sim/não | não | o raio acompanha a pressão |
| Tamanho mínimo | 0..100 % | 25 % | fração do tamanho com pressão 0 |
| Pressão controla a opacidade | sim/não | não | o teto da cobertura acompanha a pressão |

Ponta elíptica: com `(dx, dy)` do centro ao pixel (y da imagem para baixo) e `θ` o ângulo,

```text
u = dx·cos θ − dy·sen θ
v = (dx·sen θ + dy·cos θ) / redondeza
d = √(u² + v²) / raio
```

e `d` entra no perfil da ficha 05 (dureza, `smoothstep`, borda mínima de 1 px). No lápis, `d ≤ 1`
decide dentro/fora.

Pressão `p ∈ [0, 1]` (mouse = 1):

- raio do carimbo = `tamanho/2 · (mín + (1 − mín)·p)` quando a pressão controla o tamanho;
- teto da cobertura = `opacidade · p` quando controla a opacidade (no retoque, a força do efeito);
- entre duas posições do ponteiro, a pressão é interpolada linearmente em cada carimbo;
- o passo entre carimbos usa o menor raio do trecho: `máx(1, 2·raio(mín(p₀, p₁))·espaçamento)`,
  para pontas finas não ficarem pontilhadas.

Suavização ("corda puxada"): a ponta fica parada enquanto o ponteiro estiver a menos de
`R = suavização · 60 px de tela` (em px do documento: `R / zoom`); além disso, anda até ficar a `R`
do ponteiro, na direção dele. Ao soltar, a ponta alcança o último ponto, para o traço terminar onde
o usuário soltou.

Fronteira: o Qt entrega a pressão da caneta (eventos de tablet não aceitos geram o evento de mouse
equivalente; a pressão segue junto) por `qx_pointer_pressure`. Valor fora de 0..1 ou não finito
vale 1. `qx_pointer` continua existindo e usa pressão 1. ABI 6.

## Ferramentas de retoque **[A]**

Todas pintam nos pixels da camada ativa, respeitam o peso da seleção, recusam camada bloqueada,
máscara de camada como alvo e máscara rápida (com aviso no status), e geram **um** estado no
histórico por traço, com o nome da ferramenta. Traço que não muda nenhum pixel não gera estado e
devolve a camada exatamente como estava.

| Ferramenta | Atalho | "Opacidade" exibida como | Opções |
| --- | --- | --- | --- |
| Superexposição | O | Exposição | Faixa (Sombras, Meios-tons, Realces) |
| Subexposição | O | Exposição | Faixa |
| Esponja | O | Fluxo | Modo (Dessaturar, Saturar) |
| Desfoque | R | Intensidade | — |
| Nitidez | R | Intensidade | — |
| Borrar | R | Intensidade | Pintura com o dedo |

Repetir a letra alterna entre as ferramentas do grupo.

### Superexposição, subexposição e esponja

Seguem o modelo de cobertura da ficha 05: a cobertura `c` do traço cresce até o teto e o resultado é
recalculado a partir dos pixels de antes do traço (passar de novo no mesmo traço não acumula além da
exposição; um novo traço acumula). Com `e = c · seleção`, RGB em 0..1 e `L` a luma Rec. 601 do pixel
de antes:

```text
peso da faixa:  Sombras (1 − L)²   ·   Meios-tons 4·L·(1 − L)   ·   Realces L²
a = e · peso
superexposição: v' = 1 − (1 − v)(1 − a)
subexposição:   v' = v · (1 − a)
esponja, dessaturar: v' = v + (Y − v)·e
esponja, saturar:    v' = clamp(Y + (v − Y)(1 + e))      (Y = luma Rec. 601)
```

O alfa não muda e pixels com alfa 0 ficam como estão.

### Desfoque e nitidez

Efeito cumulativo por carimbo (passar de novo intensifica). Em cada carimbo, a área sob a ponta é
copiada e filtrada com o núcleo binomial 5×5 (`[1 4 6 4 1]ᵀ·[1 4 6 4 1]/256`) em RGBA
pré-multiplicado; com `k = ponta · intensidade · fluxo · seleção`:

```text
desfoque: pixel ← pixel + (média − pixel) · k · 0,5          (RGBA pré-multiplicado)
nitidez:  v ← clamp(v + 2 · k · 0,25 · (v − média))          (RGB; alfa preservado)
```

O desfoque espalha também o alfa; a nitidez ignora pixels com alfa 0. As constantes 0,5, 0,25 e
2 dão um traço perceptível sem estourar com o espaçamento padrão.

### Borrar

A ponta carrega uma amostra quadrada do tamanho do pincel. O primeiro carimbo só recolhe a cor sob
a ponta. Em cada carimbo seguinte, a amostra primeiro recolhe `(1 − intensidade)` da cor que
encontra e depois se deposita nos pixels atuais com peso `ponta · fluxo · seleção` — com intensidade
alta, a cor viaja longe.
Com **Pintura com o dedo**, a amostra começa com a cor da frente e o primeiro carimbo já pinta.
Tudo em RGBA pré-multiplicado.

## Recuperação **[A]** sobre **[P]**

Base comum: correção harmônica (Pérez, Gangnet e Blake, 2003). Para uma área `Ω` a recompor, uma
amostra `g` (ou nenhuma) e os pixels de antes `f*`:

```text
f = g + d,   Δd = 0 em Ω,   d = f* − g na borda de Ω
```

Ou seja, a textura vem da amostra e o tom/cor vem da vizinhança, sem costura. Sem amostra, `g = 0`
e a área vira o preenchimento mais suave possível a partir da borda. Os quatro canais RGBA são
resolvidos separadamente; o resultado é misturado aos pixels de antes pelo peso de cada pixel
(cobertura do traço × seleção), então a borda macia do pincel dá transição macia.

Solução numérica: grade do retângulo da área com 1 px de borda; resolve primeiro numa grade com
metade do lado (recursivo enquanto ambos os lados ≥ 8 e área > 1024), usa o resultado como ponto de
partida e termina com SOR (ω ótimo, limitado a 1,95). Área máxima por operação:
`PX_HEAL_MAX_PIXELS` = 2048 × 2048 — acima disso a operação é recusada com aviso
("use traços menores"), sem alterar a camada.

### Recuperação para manchas (J)

Pinta-se sobre a imperfeição; durante o traço, a área marcada aparece tingida (60 % em direção ao
cinza médio) para o usuário ver o que será recuperado. Ao soltar, a amostra é escolhida
automaticamente:

1. faixa de borda: pixels fora da área a até `b = clamp(lado/4, 2, 16)` px dela (distância xadrez);
2. candidatos: 16 direções × 4 distâncias (`{1; 1,5; 2,25; 3} × lado + b + 1`); a amostra deslocada
   tem de caber no documento e não pode cobrir a própria área;
3. escolhe-se o deslocamento com menor soma de quadrados das diferenças RGBA na faixa de borda
   (até ~4096 pontos amostrados).

Se nenhum candidato couber, a área é recomposta só pela borda (`g = 0`).

### Pincel de recuperação (J)

Alt+clique define a origem na camada ativa (mesmas regras do carimbo, ficha 14: origem ligada a
documento e camada, deslocamento alinhado fixado no primeiro traço). Pinta-se como o carimbo,
mostrando a amostra; ao soltar, a área pintada é recomposta com a amostra como textura e a borda do
destino como tom. Sem origem, o traço não começa e o status explica o Alt+clique.

### Correção (J)

Com uma seleção ativa, arrasta-se de dentro dela até uma área boa; ao soltar, a área selecionada é
recomposta com a amostra no deslocamento do arraste. A prévia mostra o contorno do retângulo da
seleção deslocada e a linha do arraste. Sem seleção, ou começando fora dela, o status explica o
gesto. Arraste nulo não faz nada. Um estado de histórico ("Correção").

## Interface **[A]**

- Caixa de ferramentas: grupos Recuperação (J), Desfoque/Nitidez/Borrar (R) e
  Superexposição/Subexposição/Esponja (O), junto do carimbo. Ícones próprios em `assets/icons/`.
- Barra de opções: Tamanho e Dureza; força com o nome da tabela acima; Faixa, Modo ou Pintura com o
  dedo conforme a ferramenta; botão **Ponta** abre um painel suspenso com ângulo, redondeza,
  suavização, pressão no tamanho (com tamanho mínimo, habilitado só com ela) e pressão na força.
- Automação: `tool.select` aceita `spot_heal`, `heal`, `patch`, `dodge`, `burn`, `sponge`, `blur`,
  `sharpen`, `smudge`; `tool.options` aceita `angle` (graus), `roundness`, `smoothing`, `min_size`
  (0..1), `pressure_size`, `pressure_opacity`, `range` (0..2), `saturate`, `finger`.

## Fronteira e códigos

- IDs `TOOL_SPOT_HEAL` … `TOOL_SMUDGE` = 20..28, acrescentados ao fim do registro (IDs anteriores
  preservados).
- `px_paint`: modos `PX_PAINT_DODGE`, `BURN`, `SPONGE`, `BLUR`, `SHARPEN`, `SMUDGE`, `MARK`;
  `px_stroke_begin_ex`, `px_stroke_to_pressure`, `px_stroke_set_lag`, `px_stroke_catch_up`.
- `px_heal`: `px_heal_region`, `px_heal_find_source`, `px_stroke_heal`, `px_patch_selection`.
- Editor: `tool_paint.c` (retoque), `tool_heal.c` (manchas e pincel de recuperação),
  `tool_patch.c` (correção).

## Fora desta leva

Pontas amostradas e predefinições de pincel; dinâmica por inclinação, rotação ou roda da caneta;
recuperação com amostra de outra camada ou de todas as camadas; correção no modo "destino" e
correção sensível ao conteúdo; preenchimento sensível ao conteúdo; olhos vermelhos; pincel do
histórico.
