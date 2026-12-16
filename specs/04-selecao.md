# 04 — Seleção

## Modelo **[A]**

- A seleção é uma máscara de 8 bits do tamanho do documento: 0 = fora, 255 = dentro, valores
  intermediários = seleção parcial (bordas suavizadas).
- Sem seleção, toda a imagem é editável. Uma seleção vazia (tudo 0) é tratada como “sem seleção”.
- Toda edição de pixels (pintura, preenchimento, degradê, ajustes, filtros, excluir, recortar) é
  ponderada pela máscara: `resultado = original + (editado − original) · m/255` **[A]**.

## Combinação **[P]** (convenção comum a editores de imagem)

| Modo | Atalho no gesto | Resultado `m = f(atual, nova)` |
| --- | --- | --- |
| Nova | — | `nova` |
| Adicionar | Shift ao iniciar | `max(atual, nova)` |
| Subtrair | Alt ao iniciar | `min(atual, 255 − nova)` |
| Interseção | Shift+Alt ao iniciar | `min(atual, nova)` |

O modo também pode ser escolhido na barra de opções; o modificador do gesto tem prioridade.

## Ferramentas

| Ferramenta | Gesto | Forma **[A]** |
| --- | --- | --- |
| Letreiro retangular | arrastar | retângulo alinhado aos pixels |
| Letreiro elíptico | arrastar | elipse inscrita no retângulo, borda suavizada (4×4 amostras por pixel) |
| Laço | arrastar desenhando | polígono fechado ao soltar; preenchimento par-ímpar, 4 subamostras verticais |
| Varinha mágica | clique | pixels “parecidos” com o clicado (ver abaixo) |

Um clique sem arrastar com os letreiros (modo Nova) remove a seleção **[A]**.

## Semelhança de cor (varinha e balde) **[P]**

- Tolerância 0..255. Um pixel é parecido se, para **cada** canal R, G, B e A, a diferença absoluta para
  a cor de referência for ≤ tolerância.
- Contíguo: só pixels conectados ao clicado (vizinhança de 4). Desligado: todos os parecidos da imagem.
- Amostra: camada ativa (padrão) ou composição de todas as camadas (opção “Todas as camadas”).

## Comandos **[A]**

| Comando | Atalho | Efeito |
| --- | --- | --- |
| Selecionar tudo | Ctrl+A | máscara cheia |
| Desmarcar | Ctrl+D | remove a seleção |
| Inverter seleção | Ctrl+Shift+I | `m = 255 − m` |

## Exibição **[A]**

Contorno pontilhado animado (“formigas”) na fronteira entre pixels com `m ≥ 128` e `m < 128`.
