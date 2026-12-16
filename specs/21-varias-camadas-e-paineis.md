# 21 — Várias camadas de uma vez, Navegador/Info e Canais (leva 2b)

Resto da leva 2 do mapa de lacunas: escolher várias camadas no painel Camadas, vincular camadas,
mover/alinhar/distribuir/excluir juntas, e os painéis Navegador (com as leituras do Info) e
Canais. A escolha é da sessão, não do documento; o vínculo é do documento e vai para o `.apx`.

**Procedência.** Conhecimento público **[P]** do comportamento comum de editores de imagem
(Ctrl+clique e Shift+clique para escolher várias camadas, camadas vinculadas, alinhar e
distribuir, painéis Navegador, Info e Canais) e decisões próprias **[A]**; não há item **[E]**.
Nenhum material de `knowledge-base/` entrou nesta leva (as consultas do dia, C-0033 e C-0034,
foram de material aberto e de fichas derivadas para a automação). Nenhum código de terceiros.

## Escolha de várias camadas **[A]**

| Gesto no painel Camadas | Efeito |
| --- | --- |
| clique | só a camada clicada (vira a ativa); clicar na ativa com outras escolhidas deixa só ela |
| Ctrl+clique | põe a camada na escolha e a torna ativa; numa escolhida, tira; tirar a ativa passa a vez à última escolhida; a única não sai |
| Shift+clique | escolhe a faixa entre a ativa e a clicada (a ativa não muda) |
| botão direito numa escolhida | abre o menu sem desfazer a escolha |

- A escolha mora em `Session` como **ids** (`picked`, até `SESSION_PICK_MAX` = 256) e não entra
  no histórico: escolher não suja o documento. Ids que somem (excluir, desfazer) saem sozinhos.
  A ativa sempre conta como escolhida (`edit_layer_is_picked`).
- Desfazer devolve a ativa daquele estado; se ela mudar, a ativa de antes continua escolhida,
  para o conjunto não encolher (`session.c`, `restore`).
- O estado da ponte traz `picked` e `link` por camada; a lista mostra as escolhidas
  selecionadas junto com a ativa e o selo `· vínculo N`.

## Vínculo **[A]**

- `PxLayer.link` (`uint32_t`, 0 = sem vínculo): camadas com o mesmo número andam juntas.
- **Camada › Vincular camadas** (duas ou mais escolhidas) dá às escolhidas um número novo
  (maior existente + 1); **Desvincular camadas** zera as escolhidas. Vínculo que fica com uma
  camada só é desfeito. Um estado ("Vincular camadas"/"Desvincular camadas"); pedido que não muda
  nada (já vinculadas, nenhuma vinculada) não entra no histórico.
- `.apx`: bit de opção `APX_LAYER_LINKED` (2) seguido do número em `u32`. O arquivo só sobe para a
  versão 5 se alguma camada usar o recurso (como os extras de preenchimento da ficha 19); o bit é
  recusado em versões anteriores.

## Mover, setas e excluir juntas **[A]**

- Conjunto do Mover = ativa + escolhidas + vinculadas a qualquer uma delas, só camadas de pixels
  desbloqueadas (`edit_move_set`); a ativa vai primeiro e é ela que encaixa. Arrastar move todas
  pelo mesmo deslocamento; um gesto interrompido (trocar ou fechar o documento no meio) devolve
  todas; um estado ("Mover").
- Setas (com o Mover) usam o mesmo conjunto (`edit_layers_nudge`); no limite
  `PX_LAYER_OFFSET_LIMIT` nada muda e nada entra no histórico.
- **Excluir camada** apaga as escolhidas de cima para baixo (grupo leva o conteúdo); bloqueadas
  ficam, com aviso; o documento nunca fica sem camada; um estado.

## Alinhar e distribuir **[A]**

Menus **Camada › Alinhar camadas escolhidas** e **Distribuir camadas escolhidas**: bordas
esquerdas, centros horizontais, bordas direitas, superiores, centros verticais, inferiores.

- Medem os pixels com alfa > 0 de cada camada em coordenadas do documento; grupos e camadas
  vazias ficam de fora. Qualquer escolhida bloqueada recusa a operação inteira, sem mudar nada.
- Alinhar (duas ou mais com pixels): todas vão à borda/centro comum da caixa que as contém. Centro
  com sobra ímpar arredonda como **Alinhar à seleção ou tela** (ficha 16).
- Distribuir (três ou mais): ordena pela âncora; a primeira e a última ficam; as do meio ficam a
  passos iguais, arredondados para o pixel. Já alinhadas/distribuídas → nada no histórico.
- Um estado ("Alinhar camadas"/"Distribuir camadas").

## Navegador e Info **[A]**

Aba **NAVEGADOR** no alto do painel lateral (cor, amostras, ajustes, navegador):

- Miniatura da composição sobre xadrez com o retângulo da área visível na cor de destaque.
  Clicar ou arrastar centraliza a vista naquele ponto, sem mudar o zoom.
- Zoom em escala logarítmica de 1% a 3200% (`VIEW_ZOOM_MIN/MAX`); − e + andam meia oitava. A
  vista não entra no histórico.
- Leituras do Info: posição do cursor (px do documento, arredondada para baixo), cor RGBA da
  composição sob o cursor (alfa não premultiplicado), tamanho e resolução do documento, caixa da
  seleção e da camada ativa, com a contagem de escolhidas.

## Canais **[A]**

Aba **CANAIS** ao lado de Camadas: RGB, Vermelho, Verde e Azul (miniaturas em tons de cinza da
composição, feitas só quando a aba aparece) e os canais alfa salvos (ficha 17).

- Duplo clique ou o botão de seleção: RGB carrega a luminosidade, R/G/B a intensidade do canal, um
  canal alfa a própria máscara. Substitui a seleção; um estado.
- Botões: salvar a seleção como canal (o diálogo de **Salvar seleção…**) e excluir o canal alfa.

## ABI e automação **[A]**

ABI versão **9**:

| Função | Uso |
| --- | --- |
| `qx_layer(index, 6/7, …)` | Ctrl+clique / Shift+clique (0 continua escolhendo só uma) |
| `qx_layers(op, how)` | 0 vincular, 1 desvincular, 2 alinhar, 3 distribuir (how = borda/centro 0..5), 4 excluir as escolhidas; 1 se o documento mudou |
| `qx_view(zoom, cx, cy)` | Navegador: zoom (≤ 0 mantém) e o ponto da imagem no centro da área |

O estado ganhou `picked` e `link` por camada e `view.viewport_w/h`. Comandos novos da automação
(ficha 20): `layer.pick` (`indices`, `active`), `layer.link`, `layer.unlink`,
`layer.align_picked`, `layer.distribute`, `layer.delete_picked` e `view.set` (`zoom`, `center`).

## Verificação

- Nativo (`tests/test_multi.c`): escolha (alternar, faixa, tirar a ativa, a única não sai, índices
  inválidos, escolher fora do histórico); vincular/desvincular e o vínculo de uma só; conjunto do
  Mover com vínculo e bloqueio; setas e arrasto do Mover num estado; arrasto interrompido devolvendo
  todas; alinhar à esquerda/direita/
  centro vertical, distribuir centros, recusa com menos camadas e com bloqueio; excluir escolhidas
  com bloqueada e sem zerar o documento; `.apx` v5 com vínculo, ida e volta.
- Janela (`tests/test_multi_layers_ui.py`): Ctrl/Shift+clique e clique simples no painel; menus de
  vincular, alinhar, distribuir e desvincular; setas levando as vinculadas; excluir escolhidas e
  desfazer; menu de contexto mantendo a escolha; Navegador (zoom, centro, clique na miniatura, fora
  do histórico); Info (posição, cor, tamanhos); Canais (vermelho como seleção, canal alfa
  carregado e excluído).
- Capturas nos dois temas em `artifacts/capturas/leva2b/` (área externa).

## Fora desta entrega

- Mostrar um canal sozinho na área de desenho, canais de cor direta e misturar canais.
- Mover com Ctrl escolhendo a camada pelo clique na área de desenho (seleção automática).
- Alinhar várias camadas à seleção (hoje **Alinhar à seleção ou tela** age na ativa).
- Composições de camadas. Os objetos inteligentes chegaram na 0.21 ([ficha 32](32-objetos-inteligentes.md)).
