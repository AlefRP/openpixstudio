# Transformação de camada

Esta operação transforma a camada inteira, preservando a seleção e o tamanho
do documento. O raster pode continuar fora do canvas; nenhuma borda é cortada
na operação. A interface apresenta escala X/Y em porcentagem, vínculo de
proporções, ângulo horário e deslocamentos relativos X/Y em pixels.

## Contratos

- `core/px_transform` calcula limites e reamostra o raster sem conhecer editor,
  janela ou arquivos. Rotação/escala usam o centro do raster. O resultado tem
  o menor tamanho inteiro capaz de conter seu retângulo transformado.
- A origem é deslocada para preservar o centro na grade de pixels. Quando a
  mudança de paridade exige meio pixel, a posição inteira arredonda para baixo;
  quartos de volta continuam exatos, sem borramento ou crescimento artificial.
- A interpolação é bilinear com amostras transparentes além da imagem. RGB é
  premultiplicado pelo alfa durante o cálculo e convertido novamente para RGBA
  não premultiplicado; cores escondidas em pixels transparentes não criam halos.
- Escalas devem ser positivas e finitas; ângulos finitos. Cada dimensão resultante
  fica entre 1 e `PX_MAX_DIM` (20000). Operações inválidas não alocam resultados.
- `editor/edit_transform` valida documento, bloqueio, gestos/prévias em curso e
  posição. Retângulos resultantes devem caber em ±`PX_MAX_DIM * 16` por eixo,
  evitando estouros em operações geométricas posteriores.
- Erros deixam pixels, posição e histórico inalterados. Uma transformação aceita
  grava uma entrada no histórico; identidade não cria uma entrada redundante.
- A ABI `qx_transform(handle, scale_x, scale_y, degrees, dx, dy)` usa três doubles
  e dois ints. Retorna 1 quando aceita; 0 quando rejeitada com mensagem ao host.

## Limites desta entrega

É uma transformação raster confirmada por diálogo, sem alças interativas,
perspectiva ou deformação. Reduções usam bilinear, não um filtro de área; não há
promessa de equivalência aos algoritmos proprietários de outros editores.
