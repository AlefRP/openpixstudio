# 19 — Pincéis, seleção inteligente, bibliotecas e arquivos de apoio (leva 3b)

Resto da leva 3 do mapa de lacunas: pincel do histórico, borrachas de fundo e mágica, substituição
de cor, simetria, pontas amostradas, carimbo de padrão, olhos vermelhos, laço magnético, seleção
rápida; degradê com várias paradas, preenchimento e camadas de padrão (`.apx` versão 5); amostras em
`.aco`/`.ase`, cópias para recuperação e predefinições de pincel. Tudo reutiliza o motor de pincel
(`px_paint`, fichas 05 e 18), o registro de ferramentas e o histórico de um estado por gesto.

**Procedência.** Esta ficha usa só conhecimento público **[P]** e decisões próprias **[A]**; não há
item **[E]**. Nenhum material de `knowledge-base/` (fichas brutas, descompilação, código recuperado
ou documentação gerada) entrou nesta leva; as consultas registradas no mesmo dia (C-0012, C-0013)
foram de metadados de outra tarefa e não tocam estes algoritmos. Fontes públicas:

- E. N. Mortensen, W. A. Barrett, *Intelligent Scissors for Image Composition*, SIGGRAPH 1995 —
  caminho de custo mínimo sobre a força das bordas (laço magnético).
- Operador de Sobel 3 × 3; algoritmo de Dijkstra com fila de prioridade (literatura clássica).
- Luma Rec. 601 (ITU-R BT.601), como na ficha 18.
- CIE L\*a\*b\* → XYZ com branco D50 e matriz XYZ(D50) → sRGB linear adaptada por Bradford
  (valores tabelados publicamente, p. ex. B. Lindbloom); curva de transferência do sRGB
  (IEC 61966-2-1).
- *Adobe Photoshop File Formats Specification* (publicada pela Adobe): seção Color Swatches
  (`.aco`), dados big-endian, versão 1 seguida da versão 2 com nomes UTF-16.
- Descrições públicas do Adobe Swatch Exchange (`.ase`): assinatura `ASEF`, blocos de cor
  (`0x0001`) e de grupo (`0xC001`/`0xC002`), modelos `RGB `, `CMYK`, `LAB `, `Gray` em float.
- Conversão HSB → RGB por setores de 60° (literatura de computação gráfica).

## Pincéis novos **[A]**

Todos usam `PxBrush` (tamanho, dureza, ponta, pressão, suavização) e guardam a própria ponta.

| Ferramenta | Grupo (tecla) | Comportamento |
| --- | --- | --- |
| Pincel do histórico | próprio (Y) | puxa os pixels da mesma camada (pelo id) no estado de origem do histórico; mistura pré-multiplicada; recusa se a tela mudou de tamanho ou a camada não existia naquele estado |
| Borracha de fundo | borracha (E) | apaga só pixels parecidos com a amostra (tolerância RGB 0..255) dentro do carimbo |
| Borracha mágica | borracha (E) | clique: região parecida (contígua ou não, camada ou todas) perde alfa × opacidade |
| Substituição de cor | pincel (B) | pixels parecidos recebem matiz e saturação da cor da frente (mescla Cor), mantendo a luminosidade |
| Carimbo de padrão | carimbo (S) | pinta com o padrão escolhido, alinhado ao documento ou ancorado no primeiro clique |
| Olhos vermelhos | recuperação (J) | clique (área de `máx(8, lado menor/24)` px) ou retângulo arrastado |

Amostra da borracha de fundo e da substituição: **Contínua** amostra o pixel sob o centro de cada
carimbo (antes do traço); **Uma vez** guarda a do primeiro carimbo. **Contígua** restringe aos
pixels ligados ao centro (vizinhança 4) dentro do carimbo. **Proteger a cor da frente** (borracha
de fundo) nunca apaga pixels parecidos com ela. Pixel transparente não serve de amostra.

Padrões: tolerância 50 (fundo), 60 (substituição), 32 (mágica); tamanhos 30 a 40 px.

Simetria (pincel, lápis, borracha): **Vertical**, **Horizontal** ou **as duas**, com eixos no centro
da tela; cada carimbo é repetido espelhado no mesmo gesto (um estado só). A tela mostra os eixos e
os cursores espelhados.

Olhos vermelhos: `vermelhidão = (R − máx(G, B))/255 · α`; limiar `0,30 − 0,25 · pupila`; a mancha
ligada mais forte e mais perto do centro da área é escolhida (histerese para a borda); o vermelho
vira `(G + B)/2` e a cor escurece por `escurecer`. Área sem vermelho: nada muda e não há estado.

## Seleção inteligente **[A]** sobre **[P]**

**Laço magnético (L).** Força da borda `e` = Sobel sobre a luma, normalizada para 0..1 pela borda
mais forte da imagem; custo de um passo = `1 − 0,96 · e` quando `e` passa do **Contraste** mínimo
(senão 1), vezes o comprimento (1 ou √2); Dijkstra em vizinhança 8 limitado ao retângulo dos dois
pontos mais a largura, até 1024 px de lado. Clique cria âncora presa à borda mais forte a
até **Largura** px (acima do **Contraste** mínimo); o caminho vivo segue o mouse; âncoras
automáticas a cada `10 + (100 − frequência) · 1,9` px. Enter fecha pelo caminho até a primeira
âncora, Esc cancela, Backspace volta uma âncora. Um estado ao fechar.

**Seleção rápida (W).** Pintar marca sementes; a região cresce pelos vizinhos cuja cor fica a até
`limite = mín(32 + 2√espalhamento, 140)` níveis da média das sementes e cujo salto para o vizinho
não passa de `máx(24, 0,6 · limite)` (para nas bordas), a até o tamanho do pincel das sementes. O
resultado aparece ao vivo; com seleção existente, Nova vira Adicionar; Alt subtrai; Esc restaura.

## Bibliotecas **[A]**

| Biblioteca | Origem | Limite | Arquivo (pasta de dados do usuário, `biblioteca/`) |
| --- | --- | --- | --- |
| Pontas amostradas | Editar → Definir ponta de pincel (imagem visível na seleção) | 64, lado ≤ 512 px | `pontas/ponta-NNN.png`, cinza, preto = tinta |
| Padrões | Editar → Definir padrão… (retângulo da seleção) | 64, lado ≤ 2048 px | `padroes/padrao-NNN.png` + `padroes.json` (nomes) |
| Predefinições de pincel | barra de opções → Predefinições → Salvar o pincel atual | 200 | `predefinicoes-pincel.json` |

Tinta da ponta = `(1 − luma) · α`. Remover uma ponta volta os pincéis que a usavam à redonda;
uma predefinição com ponta que não existe mais também usa a redonda. Só nomes simples de arquivo
são aceitos no índice (nada de `..` ou caminhos). Predefinições guardam tamanho, dureza, opacidade,
fluxo, espaçamento, ângulo, redondeza, tamanho mínimo, suavização, pressão e ponta; as cinco de
fábrica não saem.

## Degradê com paradas **[A]**

`PxGradient`: 2 a 16 paradas `(posição 0..1, RGBA 0..1 não pré-multiplicado)` em ordem não
decrescente; entre duas paradas a cor (e a opacidade) vai em linha reta; fora delas vale a ponta.
Inverter espelha as posições (`p → 1 − p`). Duas paradas nas pontas equivalem ao degradê de duas
cores da ficha 16 (diferença ≤ 1 nível).

- Ferramenta Degradê: a prévia na barra de opções abre o **Editor de degradê** (predefinições,
  faixa com paradas, cor, opacidade, posição, remover). Clique na faixa cria parada com a cor do
  ponto; arrastar move; arrastar para baixo ou Delete remove (mínimo 2). **Usar frente → fundo**
  volta às cores atuais (0 paradas); com paradas, "Frente → transparente" fica desabilitado.
- Camada de preenchimento de degradê: o mesmo editor no diálogo. Duas paradas nas pontas são
  gravadas como as duas cores, para o projeto continuar na versão 4.

## Padrões no preenchimento **[A]**

- **Editar → Preencher**: Conteúdo **Cor** ou **Padrão** (com padrões na biblioteca). O padrão se
  repete a partir do canto da tela, com opacidade, modo e Preservar transparência; um estado.
- **Camada → Nova camada de preenchimento → Padrão…**: escala 10..1000 % (tamanho do ladrilho),
  repetição a partir do canto da tela. A camada guarda a própria referência ao padrão (contagem de
  referências): remover o padrão da biblioteca não muda a camada. Ao editar, "Padrão atual" mantém
  o que a camada tem.

## Arquivos de apoio

### `.apx` versão 5 **[A]**

Só quando alguma camada de preenchimento tem paradas ou padrão; senão o arquivo continua na versão
mais antiga possível. Depois dos campos da versão 4 de cada preenchimento: `u8` número de paradas
(0 ou 2..16), paradas (`f32` posição + 4 `f32` RGBA), `u8` tem padrão e, se tiver, o PNG RGBA.
Número 1 ou maior que 16, valores fora da faixa ou PNG inválido recusam o arquivo. Detalhes na
ficha 09.

### Amostras `.aco` / `.ase` **[P]** com decisões **[A]**

Painel AMOSTRAS: **Carregar amostras** cria um grupo com o nome do arquivo (nome repetido ganha
número; clique direito no título remove); **Salvar Minhas cores** grava `.aco` ou `.ase`. Os grupos
carregados são lembrados entre sessões.

- Leitura (`src/io/px_swatch.c`): formato pelo conteúdo; RGB, HSB, CMYK (no `.aco`, 0 = 100 % de
  tinta), Lab (`.aco`: L 0..10000, a/b com sinal ÷ 100; `.ase`: L 0..1) e cinza; espaços de
  catálogo (Pantone e afins) são pulados. Até 4096 amostras; nomes UTF-16 → UTF-8 (pares
  substitutos), cortados em 63 bytes sem partir caractere.
- Gravação: sempre RGB com nome; `.aco` com a seção 1 e a seção 2; `.ase` com cores comuns, sem
  grupos; troca atômica do arquivo.
- **[A] limitação**: CMYK e Lab são convertidos sem perfil de cor (aproximação). O cinza é lido
  como porcentagem de preto (0 = branco) nos dois formatos — a especificação do `.aco` dá só a faixa
  0..10000; a escolha segue o modo Tons de cinza medido em tinta e pode inverter arquivos que usem
  a outra convenção.

### Cópias para recuperação **[A]**

A cada intervalo (Preferências → Arquivos, 0..60 min, padrão 2; 0 desliga), cada documento alterado
desde a última cópia é gravado como `.apx` em `recuperacao/` na pasta de dados, sem mudar o caminho
nem o estado "alterado". Cada execução tem um índice JSON e uma trava (`QLockFile`); salvar ou
fechar apaga a cópia daquele documento. Ao abrir, cópias de execuções sem trava viva (queda) são
oferecidas: **Recuperar** abre como documentos alterados, com o caminho original quando era um
projeto `.apx`; **Descartar** apaga; **Depois** mantém para a próxima abertura. Outra janela aberta
do programa nunca tem as cópias tomadas. Cópia ilegível não abre e o motivo vai para a barra de
status.

## Fronteira e códigos

ABI versão 7 (`ui/native.py` e `src/bridge`):

| Função | Uso |
| --- | --- |
| `qx_history_source(index)` | estado de origem do pincel do histórico |
| `qx_define_tip`, `qx_tip_load/save/remove/preview` | pontas amostradas (números a partir de 1) |
| `qx_define_pattern`, `qx_pattern_load/save/remove/preview` | padrões (índices a partir de 0) |
| `qx_gradient_stops(count, values)` | paradas da ferramenta; count 0 = cores da frente e do fundo |
| `qx_fill_pattern(index, opacity, mode, preserve)` | Editar → Preencher com padrão |
| `qx_fill_layer` / `qx_fill_default` | 95 floats: os 13 da ficha 17, padrão (−1 = manter), nº de paradas, 16 × 5 |
| `qx_swatches_read` / `qx_swatches_write` | amostras `.aco`/`.ase` (até 4096, nomes de 64 bytes) |
| `qx_save_recovery(index, path)` / `qx_open_recovery(path, original, name)` | cópias para recuperação |

Estado JSON: `settings.gradient_stops`, `fill.stops`, `fill.pattern` (`[w, h]`), `library`
(`tips`, `patterns`), `sessions[].serial`. Entradas da ABI são conferidas na ponte: contagens,
números finitos, ordem das paradas, faixas de cor e tamanhos de buffer.

## Fora desta leva

- Dinâmica por inclinação e rotação da caneta (o Qt entrega; o motor ainda não usa).
- Preenchimento sensível ao conteúdo.
- Grupos dentro de um `.ase` viram um grupo só (o do arquivo); amostras especiais não convertidas.
- Atalhos editáveis.
