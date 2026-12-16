# 14 — Carimbo da camada ativa

Implementação própria a partir do fluxo público de ferramenta de clonagem, resumido
nas notas de pesquisa em `docs/research/` (fora do controle de versão). Não usa
código nem dados de terceiros.

- Ferramenta S; Alt+clique dentro do documento define um pixel de origem.
- Origem vinculada ao identificador de documento e de camada. Se o usuário tenta
  pintar em outra camada/documento, exige nova origem e informa isso no status.
- O primeiro destino determina um deslocamento inteiro entre origem e destino.
  Os traços seguintes preservam esse deslocamento (modo alinhado).
- Cada traço amostra um snapshot da camada ativa anterior ao traço: nunca amostra
  os pixels que ele próprio acabou de escrever.
- O carimbo reutiliza o motor de pincel para tamanho, dureza, opacidade, fluxo e
  espaçamento. A composição da amostra é alpha-over e respeita o peso da seleção.
- Pixels fora do raster de origem ou totalmente transparentes não alteram o destino.
  O destino é limitado ao documento. Camadas bloqueadas recusam pintura.
- A prévia exibe círculo de destino e cruz de origem. Uma operação realmente
  alterada gera uma entrada no histórico; Alt+clique e traços sem mudança não geram.
- Como os pincéis existentes, interromper o gesto confirma a parte já pintada.
  Desfazer é o caminho para reverter um traço confirmado.

Fronteira: `px_clone` é uma API de domínio sobre o motor compartilhado `px_paint`;
`tool_clone` liga gestos a essa API e ao histórico. O núcleo não conhece Qt, GLFW
ou coordenadas de tela. `TOOL_CLONE` foi acrescentado ao final do registro para
preservar os IDs anteriores.

O pincel de recuperação ([ficha 18](18-pincel-e-retoque.md)) usa o mesmo modelo de
origem (Alt+clique, vínculo a documento e camada, deslocamento alinhado) e, ao soltar,
recompõe a área pintada com bordas harmônicas. A pressão da caneta vale para o carimbo
como para os demais pincéis.

Não inclui fonte em outra camada/documento, fonte rotacionada/escalada, padrões ou
modo desalinhado.
