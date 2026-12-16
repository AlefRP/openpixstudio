# 28 — Photoshop (PSD) em camadas

Leva 6, parte A, do mapa de lacunas. Abrir `.psd`/`.psb` com as camadas e gravar `.psd` com
as camadas, em vez de só a imagem composta. Leitor e gravador próprios
(`src/io/px_psd.c`), escritos a partir da especificação pública da Adobe, “Adobe Photoshop
File Formats Specification” **[P]**; nada vem de engenharia reversa. As escolhas de
mapeamento para o modelo do Alpha Pix são decisão própria **[A]**.

## Leitura **[P]**

| Item | Aceito |
| --- | --- |
| Arquivo | PSD (versão 1) e PSB (versão 2: comprimentos de 8 bytes, contagens de linha de 4 bytes) |
| Modo e profundidade | RGB e tons de cinza, 8 ou 16 bits por canal (16 é reduzido a 8 com arredondamento) |
| Compressão dos canais | RAW, RLE (PackBits), ZIP e ZIP com predição horizontal (8 e 16 bits) |
| Camadas de pixels | posição, nome (bloco `luni`; sem ele, o nome Pascal em MacRoman), opacidade, visibilidade, modo de mesclagem (27 chaves; `pass` vira Normal), recorte, bloqueio (`lspf`: pixels, posição ou tudo) |
| Máscara de camada | canal −2 (ou −3, a máscara “real” quando há também uma vetorial) com o retângulo, a cor padrão, desativada e invertida; o raster da camada cresce para cobrir a máscara |
| Grupos | `lsct`/`lsdk`: o fim de grupo (tipo 3) abre, o registro do grupo (1 ou 2) fecha; nome, opacidade, visibilidade e o modo do bloco. Até 64 níveis; um nível a mais entra no grupo de fora. Sem fechamento, o grupo é fechado no topo |
| Cor sólida (`SoCo`) | vira camada de preenchimento de cor sólida; com máscara vetorial (`vmsk`/`vsms`) não invertida, camada de forma (ficha 26) com o caminho (regra par-ímpar) |
| Máscara vetorial em outra camada | a cobertura do caminho entra na máscara de camada (multiplicada pela máscara de pixels, se houver) |
| Sem camadas | a imagem composta (RAW ou RLE) vira a camada “Fundo”; a cor gravada sobre branco é desfeita quando há transparência |
| Canais alfa | canais além da cor e da transparência da composta viram canais do documento, com os nomes Unicode do recurso 1045 (“Alfa N” sem eles) |
| Resolução | recurso 1005 (`ResolutionInfo`) |

Recusado com mensagem, sem abrir pela metade: assinatura ou versão inválidas, CMYK, Lab,
indexado, bitmap, duotone, multicanal, 1 ou 32 bits, lados acima de 20000 px, camada maior
que 20000 px ou fora da faixa de posições, canal que não descomprime, estrutura de grupos
inválida e memória acima do orçamento (`px_budget_allows`).

Ficam de fora, contados no relatório: camadas de ajuste (`levl`, `curv`, `hue2`, `CgEd` e as
demais chaves de ajuste), preenchimentos de degradê e padrão sem pixels gravados e máscaras de
grupo (o Alpha Pix não tem). Texto, objeto inteligente e preenchimento de degradê/padrão com
pixels entram como camadas de pixels.

## Gravação **[A]**

| Item | Regra |
| --- | --- |
| Formato | PSD versão 1, RGB, 8 bits; canais em RLE; composta RLE com transparência (contagem de camadas negativa) e cor sobre branco, como o Photoshop grava |
| Camadas | ordem de baixo para cima; nome em `luni` e em Pascal (MacRoman, o que falta vira `_`); opacidade, visibilidade, modo, recorte; bloqueio como `lspf` “bloquear tudo” |
| Máscara | canal −2 do tamanho da camada, com a cor padrão e o estado desativado |
| Grupos | fim de grupo, filhos e registro do grupo (`lsct` tipo 1). Os grupos do Alpha Pix são isolados: o modo vai como está (Normal = `norm`, nunca `pass`) para a aparência ser a mesma |
| Texto, preenchimento e forma | gravados como pixels (o arquivo não leva a origem editável) |
| Estilo de camada | incorporado aos pixels numa cópia (`px_doc_bake_style`); o documento aberto não muda. Estilo de grupo fica de fora |
| Camada de ajuste | fica de fora; a composta do arquivo já tem o efeito |
| Resolução | recurso 1005 |
| Tamanho final | Exportar com outro tamanho redimensiona uma cópia do documento inteiro (camadas, máscaras e caminhos) |
| Limites | lado até 30000 px e até 32767 registros (limites do PSD); seção acima de 4 GB é recusada |
| Escrita | atômica (`.tmp` + renomeação) |

## Relatório e interface **[A]**

| Item | Regra |
| --- | --- |
| Abrir | `.psd`/`.psb` em Abrir, Colocar e arrastar. A barra de status diz o que não teve equivalente: “16 bits por canal convertidos para 8.”, “2 camadas de ajuste ou sem equivalente ficaram de fora.” etc. (`px_psd_report_text`) |
| Exportar | botão PSD no diálogo Exportar: “PSD · com camadas”, sem Qualidade nem Manter transparência; o tamanho estimado codifica o documento reduzido. A barra de status resume o que foi achatado ou deixado de fora |
| Projeto | o `.apx` continua sendo o formato completo: salvar em PSD é exportar; o documento não passa a apontar para o `.psd` |
| Automação | `doc.export` aceita `.psd`; `convert`, `run --out` e `batch --format psd` também. `doc.open`, `info` e `batch` leem `.psd`/`.psb` |
| Diálogo estreito | abaixo de 760 px de largura o rodapé da prévia mostra só “≈ 81,2 KB” (dica: “Tamanho estimado do arquivo”) |

## Fronteira

| Peça | Papel |
| --- | --- |
| `src/io/px_psd.{h,c}` | `px_psd_decode`/`load`, `px_psd_encode`/`save`, `PxPsdReport`, `px_psd_report_text` |
| `src/io/px_io.c` | `px_io_open_noted`: `.psd`/`.psb` vão para o leitor novo e devolvem a nota |
| `src/io/px_image.c` | `PX_FORMAT_PSD = 5`, `px_image_export_noted`, estimativa com o documento reduzido |
| `src/io/px_tiff.c` | `px_packbits_decode` passou a ser público (o PSD usa o mesmo) |
| ABI | sem função nova: `qx_export` recebe o formato 5; `ui/native.py` ganha `FORMAT_PSD` |

## Verificação

- `tests/test_psd.c` (1773 verificações): ida e volta de camadas com nome Unicode (inclusive
  fora do plano básico), posição negativa, opacidade, oculta, modo, recorte, bloqueio e máscara
  desativada; grupos aninhados com composição igual (diferença ≤ 1); relatório da gravação
  (ajuste, preenchimento, estilo incorporado sem mexer no documento); composta sem camadas;
  arquivos montados à mão em 16 bits (seção principal e bloco `Lr16`) com RAW, ZIP, ZIP com
  predição e RLE; cor sólida com máscara vetorial e canal alfa nomeado; recusas com mensagem;
  todos os prefixos de um arquivo e 3000 arquivos com bytes trocados (recusa ou documento com
  estrutura válida, nunca queda); exportar com redimensionamento e abrir do disco.
- `tests/test_qt_ui.py::test_export_psd_keeps_layers_and_reopens`: botão PSD no diálogo,
  exportar pela janela, reabrir com as mesmas camadas.
- Conferência independente com o psd-tools 1.27 (ambiente à parte, fora do projeto): um PSD
  gravado pelo Alpha Pix (grupo, máscara, texto, forma, camada oculta) é lido com os mesmos
  nomes, modos, opacidades e máscara, e a composta gravada é idêntica à prévia do motor (a
  recomposição das camadas pelo psd-tools difere em até 2 níveis). PSDs gravados pelo
  psd-tools em 8 bits RLE, 8 bits ZIP com predição e 16 bits ZIP abrem com grupo, modos e nomes
  certos, e a composição difere da do psd-tools em até 1 nível.

## Limitações

- Ajustes, efeitos de camada, objetos inteligentes, texto editável, máscaras de grupo e grupos
  “atravessar” não têm equivalente direto; os grupos lidos são isolados, então um filho com modo
  diferente de Normal num grupo `pass` pode compor diferente do Photoshop.
- O perfil ICC do recurso 1039 é convertido para sRGB na abertura desde a 0.19 ([ficha 30](30-perfis-de-cor-icc.md)); a gravação não leva perfil.
- Não gravamos 16 bits, CMYK nem a origem de texto e forma; sem um Photoshop disponível, a
  compatibilidade da gravação foi conferida com leitores independentes, não com o próprio
  Photoshop.
