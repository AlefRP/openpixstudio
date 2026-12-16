# 09 — Formatos de arquivo

## Projeto `.opx` (formato próprio, versão 1) **[A]**

Guarda tudo o que o documento tem: camadas, propriedades, deslocamentos e seleção. Inteiros e reais
em **little-endian**; reais em IEEE-754 de 32 bits; textos em UTF-8 com prefixo de tamanho.

```text
Cabeçalho
  4 bytes   assinatura "APX1"
  u32       versão do formato (1)
  u32       largura
  u32       altura
  f32       resolução (ppi)
  u32       número de camadas (≥ 1)
  u32       índice da camada ativa
  u32       flags (bit 0: há seleção)

Para cada camada, de baixo para cima
  u32 + bytes   nome
  u8            visível (0/1)
  u8            bloqueada (0/1)
  u32 + bytes   identificador do modo de mesclagem (ficha 03)
  f32           opacidade 0..1
  i32, i32      deslocamento x, y
  u32, u32      largura, altura do raster
  u32 + bytes   pixels em PNG RGBA de 8 bits

Se flag bit 0
  u32 + bytes   seleção em PNG cinza de 8 bits, do tamanho do documento
```

Regras de leitura:
- A assinatura antiga "PHX1" (arquivos `.phx`, anteriores ao nome OpenPix Studio) é aceita na leitura;
  o projeto abre sem caminho próprio, e salvar grava um novo `.opx`.
- Assinatura ou versão desconhecida → erro “arquivo não é um projeto OpenPix Studio compatível”.
- Qualquer tamanho que ultrapasse o fim do arquivo → erro, nada é aberto pela metade.
- Raster com tamanho diferente do declarado → erro.
- Índice de camada ativa inválido → camada de cima.
- Raster, máscara ou seleção com lado maior que 20000 px → erro, decidido pelo cabeçalho do PNG
  (nada é alocado antes).
- Deslocamento de camada fora de ±262144 px (`PX_LAYER_OFFSET_LIMIT`) → trazido para o limite;
  resolução não finita ou ≤ 0 → 72 ppi.

Gravação **[A]**: o projeto é escrito em `<arquivo>.tmp` e renomeado por cima do destino. Se
faltar disco ou permissão, o arquivo anterior fica intacto e o temporário é removido.

### Versão 2: máscara e origem

Descrita na [ficha 15](15-mascara-texto-e-efeitos.md): um byte de extras por camada depois do PNG.

### Versão 3: grupos e camadas de ajuste **[A]**

Usada quando alguma camada é grupo, ajuste ou filha de um grupo. Depois dos extras da versão 2,
cada camada grava:

```text
  u32           identificador da camada (≠ 0, único no documento)
  u32           identificador do grupo pai (0 = raiz)
  u8            tipo: 0 raster, 1 grupo, 2 ajuste

Se tipo = 2 (ajuste)
  u32 + bytes   identificador do ajuste (ficha 06; filtros não são aceitos)
  8 × f32       parâmetros, na ordem do registro
  4 ×           curva (RGB, R, G, B): u32 pontos (2..16) + pares f32 (x, y)
  u32           semente
  4 + 4 bytes   cor de frente e de fundo (RGBA)
```

Regras de leitura: parâmetro fora da faixa do ajuste, curva com x fora de ordem ou de 0..1, pai
inexistente ou que não é grupo, ciclo, profundidade maior que 64 ou identificador repetido → erro.
Grupos guardam um raster de 1 × 1 no lugar dos pixels; camadas de ajuste, um raster transparente do
tamanho da tela.

### Versão 4: recorte, preenchimento, guias e canais alfa **[A]**

Usada quando alguma camada está recortada ou é de preenchimento, ou quando o documento tem guias
ou canais ([ficha 17](17-camadas-e-documento.md)). Cada camada grava, depois dos campos da versão 3:

```text
  u8            opções da camada (bit 0: máscara de recorte; os demais bits são 0)

Se tipo = 3 (preenchimento)
  u8            0 cor sólida, 1 degradê
  u8            forma do degradê (0 linear, 1 radial, 2 angular, 3 refletido, 4 losango)
  u8            inverter (0/1)
  4 × f32       cor (RGBA 0..1)
  4 × f32       cor final do degradê (RGBA 0..1)
  f32           ângulo em graus (−360..360)
  f32           escala (0,1..10)
```

Depois da seleção, o documento grava:

```text
  u32           número de guias (0..64)
  cada guia     u8 vertical (0/1), f32 posição em pixels (±262144)
  u32           número de canais alfa (0..32)
  cada canal    u32 + bytes nome (UTF-8), u32 + bytes PNG cinza do tamanho do documento
```

Regras de leitura: bits de opção desconhecidos, valores fora das faixas acima, números não finitos,
mais guias ou canais que o limite e canal com tamanho diferente do documento → erro. Os pixels de
uma camada de preenchimento são gerados de novo a partir da especificação ao abrir; o PNG gravado
é só uma cópia para leitores antigos. Cores e medidas em `f32` já servem a um motor de 16 bits.

### Versão 5: degradê com paradas e padrão **[A]**

Usada só quando alguma camada de preenchimento tem paradas de degradê ou é de padrão
([ficha 19](19-pinceis-selecao-e-bibliotecas.md)); senão vale a versão mais antiga possível. O tipo
de preenchimento ganha o valor 2 (padrão), e cada preenchimento grava, depois dos campos da versão 4:

```text
  u8            número de paradas (0 = só as duas cores; senão 2..16)
  cada parada   f32 posição (0..1), 4 × f32 cor RGBA (0..1), em ordem não decrescente
  u8            tem padrão (0/1)
  se tiver      u32 + bytes PNG RGBA do padrão
```

A escala de um preenchimento de padrão é o tamanho do ladrilho (0,1..10). Número de paradas 1 ou
acima de 16, posições fora de ordem, valores fora da faixa, preenchimento de padrão sem padrão ou
PNG inválido → erro.

### Versões 6 a 9 **[A]**

Cada versão só é usada quando o documento precisa dela; as anteriores continuam abrindo.

| Versão | Quando | Onde está o detalhe |
| --- | --- | --- |
| 6 | ajuste com parâmetros além dos de cor e curva (lista de `f32`) | `src/io/px_opx.c` (`OPX_VERSION_WIDE_PARAMS`) |
| 7 | estilos de camada e opacidade do preenchimento | [ficha 23](23-estilos-de-camada.md) |
| 8 | camada de forma: depois do preenchimento, `u8` tem caminho e, se tiver, `u32 n` + `n` `f32` na forma serializada | [ficha 26](26-caminhos-e-formas.md) |
| 9 | objeto inteligente: `u8` por camada e, se tiver, 8 cantos `f64`, largura e altura `u32` e o original em PNG | [ficha 32](32-objetos-inteligentes.md) |

## Importação

A imagem vira um documento com uma camada “Fundo” (exceto PSD/PSB, que têm camadas). O perfil
ICC embutido (PNG, JPEG, TIFF, PSD) é convertido para sRGB na abertura
([ficha 30](30-perfis-de-cor-icc.md)).

| Formato | Extensões | Leitor | Observações |
| --- | --- | --- | --- |
| PNG, JPEG, BMP, TGA, GIF | `.png` `.jpg` `.jpeg` `.bmp` `.tga` `.gif` | stb_image **[P]** | GIF abre o primeiro quadro |
| Radiance HDR | `.hdr` `.pic` | próprio | RGBE e XYZE, RLE novo e antigo, orientação |
| Pixar | `.pxr` | próprio | 8/16 bits, tiles e RLE por pacotes |
| Cineon, DPX | `.cin` `.dpx` | próprio | 10/16 bits, big/little-endian, orientação |
| TIFF | `.tif` `.tiff` | próprio | 8/16 bits, RGB/RGBA/cinza, PackBits/LZW/Deflate |
| PSD, PSB | `.psd` `.psb` | próprio | camadas, grupos e máscaras ([ficha 28](28-psd-em-camadas.md)) |
| PCX | `.pcx` | próprio | 1/2/4/8 bits indexados, planar e 24 bits |
| WBMP | `.wbmp` | próprio | 1 bit, tipo 0 |
| PNM, PAM, PFM | `.pbm` `.pgm` `.ppm` `.pnm` `.pam` `.pfm` | próprio | P1–P7, PF e Pf |

Os leitores próprios de PCX, WBMP, PNM/PAM/PFM, Radiance HDR, Pixar, Cineon/DPX, TIFF e PSD não
usam o stb; a escolha do leitor na abertura é pela extensão. Cineon e DPX escolhem a variante e a
ordem de bytes pela mágica. O stb continua compilado como alternativa apenas para conteúdo HDR
sem extensão reconhecida **[A]**. PSD e PSB são reconhecidos por extensão em `px_io.c`.

## TIFF **[P]**

Leitor e gravador próprios (`src/io/px_tiff.c`), escritos a partir da especificação pública TIFF 6.0.
Não usam o stb.

Leitura — 8 bits por canal, imagens em strips:

| Item | Aceito |
| --- | --- |
| Canais | RGB, RGBA, cinza, cinza + alfa |
| Compressão | nenhuma, PackBits, LZW, Deflate (zlib) |
| Preditor | horizontal (2), desfeito na leitura |
| Ordem de bytes | `II` (little-endian) e `MM` (big-endian) |

Recusado com mensagem, sem abrir pela metade: tiles, paleta, 16 bits, planos separados,
orientação diferente de 1, amostras não inteiras, CMYK/Lab, BigTIFF, dimensões acima de
20000 px e strip fora do arquivo.

Gravação: RGBA de 8 bits, uma strip, sem compressão, `ExtraSamples = 2` (alfa não associado),
escrita atômica (`.tmp` + renomeação).

Regra do LZW: a largura do código cresce em 9→12 bits quando o próximo código livre atinge
`2^largura - 1`; o decodificador antecipa em um código porque fica uma entrada atrás do
codificador. Validado contra o libtiff (via Pillow) em ambos os sentidos — fixtures conhecidas
são lidas e o arquivo gravado é aberto por leitor externo.

## PCX **[E]**/**[P]**/**[A]**

Leitor e gravador próprios (`src/io/px_pcx.c`), a partir da especificação pública PCX **[P]** e da
ficha 05.

Leitura:

- Cabeçalho de 128 bytes com marca `0x0A`, versão aceita **0 ou 2 a 5**, codificação **1 (RLE)**,
  bits por pixel por plano **1, 2, 4 ou 8**, retângulo `xmin/ymin/xmax/ymax` little-endian e
  `bytesPerLine` par e limitado ao mínimo necessário (arredondado para par) **[E]**. Largura e
  altura saem do retângulo; qualquer lado acima de `PX_MAX_DIM` é recusado antes de alocar. O
  arquivo precisa ter mais de 128 bytes.
- A resolução horizontal (`hres`) vira `ppi` do documento quando está entre 1 e 10000; fora disso
  fica 72 ppi **[A]**.
- Tipo de paleta aceito: 0 (normalizado para 1), 1 (cor) e 2 (cinza) **[E]**. Para 1/2/4 bits e
  planar, a paleta de 16 cores vem dos 48 bytes do cabeçalho; na versão 3 com paleta zerada vale
  a paleta EGA fixa **[E]**; sem paleta no cabeçalho, fora da versão 3, usa-se uma rampa de cinza
  determinística **[A]**. O tipo 2 sempre usa cinza (escala pelo maior índice).
- 8 bits com 1 plano: paleta de 256 cores no fim do arquivo, marcador `0x0C` seguido de 768 bytes,
  procurado exatamente a **769 bytes do fim**; se faltar ou estiver deslocado, é erro **[E]**.
  Exceção **[A]**: com tipo de paleta 2 (cinza), a paleta final é dispensável.
- Modos aceitos: 1/2/4 bits com 1 plano (índice empacotado, MSB primeiro); 1 bit com 2 a 4 planos
  (índice de 2 a 4 bits, plano 0 = bit menos significativo); 8 bits com 1 plano (indexado) ou 3
  planos (RGB, um byte por canal) **[E]**. Outras combinações de bits e planos são recusadas.
- RLE por linha: bytes `0xC1..0xFF` repetem o byte seguinte 1..63 vezes; `0xC0` (contagem zero),
  repetição que ultrapassa a linha ou dados insuficientes são erro **[E]**. O raster termina antes
  da paleta final; bytes extras são ignorados.
- Os pixels saem em RGBA8 com alfa 255; a leitura é feita linha a linha, sem decodificar o arquivo
  inteiro em memória além do buffer de saída.

Gravação **[A]**:

- Versão 5, codificação RLE, 24 bits RGB (3 planos de 8 bits), `xmin = ymin = 0`,
  `xmax = largura - 1`, `ymax = altura - 1`, resoluções 72 DPI, `bytesPerLine = 3 × largura`
  arredondado para par e tipo de paleta 1. Os 16 trios do cabeçalho recebem uma rampa de cinza
  (não usada pelo 24 bits); não há paleta final.
- Alfa é composto sobre branco; a transparência não é guardada (a barra de status avisa se havia
  alfa). RLE por linha com literais e repetições de até 63; valores `0xC0` ou maiores são
  escapados.
- Recusas com mensagem: marca, versão, codificação, profundidade, tipo de paleta, combinação de
  planos, `bytesPerLine`, retângulo, dimensões, paleta de 256 ausente/deslocada, RLE inválido ou
  truncado e orçamento de memória.

## WBMP **[E]**/**[P]**/**[A]**

Leitor e gravador próprios (`src/io/px_wbmp.c`), a partir da especificação pública WBMP (WAP
Forum) **[P]** e da ficha 05.

- Cabeçalho: primeiro byte **0** (tipo sem compressão); campo fixo lido como inteiro de
  continuação e obrigatoriamente **0**; largura e altura em inteiros multi-byte de 7 bits (bit
  `0x80` continua, primeiro grupo mais significativo), no máximo 5 bytes **[E]**. Tipo diferente
  de 0, campo fixo diferente de 0, mais de 5 bytes, overflow de 32 bits, dimensão zero, lado acima
  de `PX_MAX_DIM` e raster truncado são recusados.
- Profundidade de 1 bit; linhas em `(largura + 7) / 8` bytes, linha a linha, com os bits de sobra
  ignorados; pixels opacos; documento em 72 DPI (o WBMP não guarda resolução) **[E]**.
- Polaridade invertida **[E]**: os bytes do arquivo são complementados na leitura e de novo na
  gravação. Decisão de mapeamento **[A]**: no arquivo, bit 0 = branco e bit 1 = preto; depois do
  complemento, bit 1 = branco e bit 0 = preto. Na gravação, o limiar é a luminância Rec. 601
  arredondada (`(299R + 587G + 114B + 500) / 1000`): menor que 128 vira preto, 128 ou mais vira
  branco; os bits de sobra ficam brancos (0 no arquivo); alfa é composto sobre branco.
- Exportação: bytes `0, 0`, largura e altura em base 128 (mais significativo primeiro), raster
  complementado. A barra de status avisa que os tons viraram preto e branco.

## PNM, PAM e PFM **[E]**/**[P]**/**[A]**

Leitor e gravador próprios (`src/io/px_pnm.c`), a partir das especificações públicas Netpbm
(PBM/PGM/PPM/PAM e PFM) **[P]** e da ficha 05.

Leitura — a variante vem da **mágica**, não da extensão: qualquer extensão da família
(`.pbm`, `.pgm`, `.ppm`, `.pnm`, `.pam`, `.pfm`) aceita P1–P7, PF e Pf **[A]**. Mágica ausente,
`P0`, `P8` e afins são recusadas com mensagem explícita. Dimensões zero ou acima de `PX_MAX_DIM`,
cabeçalho/raster truncado e orçamento de memória são recusados antes da alocação.

| Mágica | Formato | Leitura → RGBA8 **[A]** |
| --- | --- | --- |
| P1, P4 | PBM (ASCII, binário) | bit 1 = preto, bit 0 = branco **[P]**; opaco |
| P2, P5 | PGM (ASCII, binário) | cinza em R, G e B; opaco |
| P3, P6 | PPM (ASCII, binário) | RGB; opaco |
| P7 | PAM (binário) | `DEPTH` 1 = cinza, 2 = cinza + alfa, 3 = RGB, 4 = RGBA; `TUPLTYPE` conhecido é conferido contra `DEPTH` (`BLACKANDWHITE`, `GRAYSCALE`, `BLACKANDWHITE_ALPHA`, `GRAYSCALE_ALPHA`, `RGB`, `RGB_ALPHA`); ausente, o `DEPTH` decide; desconhecido ou divergente é erro |
| PF, Pf | PFM (float 32 bits) | PF = RGB, Pf = cinza; opaco; linhas gravadas de baixo para cima **[P]** |

- Texto: espaços e comentários `#` até o fim da linha são pulados entre tokens; P1 aceita bits
  contíguos ou separados; dados excedentes depois do raster são erro **[E]/[A]**.
- Cabeçalho PAM: linhas `CHAVE valor` com `WIDTH`, `HEIGHT`, `DEPTH`, `MAXVAL`, `TUPLTYPE`
  (opcional, pode repetir) e `ENDHDR`; comentários `#`, linhas vazias e CRLF são aceitos;
  palavra-chave desconhecida, chave repetida, campo ausente ou `ENDHDR` ausente são erro.
- `MAXVAL` aceito de 1 a 65535 **[A]** (a ficha não fixava o limite superior); acima de 255 as
  amostras ocupam 2 bytes em **big-endian** **[P]**. Amostras acima do `MAXVAL` são erro. A
  conversão para 8 bits arredonda: `(amostra × 255 + MAXVAL / 2) / MAXVAL`. Documentos de 16 bits
  marcam `depth_reduced`, e a abertura avisa “16 bits por canal convertidos para 8.”.
- PAM/PFM também são reduzidos a 8 bits; PFM não marca `depth_reduced` **[A]**. Para PFM, a
  escala deve ser finita e diferente de zero: o **sinal** escolhe a ordem de bytes (negativo =
  little-endian, positivo = big-endian) e a magnitude não é aplicada **[A]**. Cada float linear é
  limitado a 0..1 e arredondado (`v × 255`); NaN e valores ≤ 0 viram 0 e valores ≥ 1 viram 255
  **[A]**.

Gravação **[A]** — o formato vem da extensão, sempre com MAXVAL 255 ou float 0..1 e alfa
composto sobre branco (a barra de status avisa a perda de transparência ou de cor):

| Extensão | Variante gravada | Canais |
| --- | --- | --- |
| `.pbm` | P4 binário, 1 bit; luminância < 128 vira preto (1); sobra branca (0) | 1 |
| `.pgm` | P5 binário, 8 bits; luminância Rec. 601 arredondada | 1 |
| `.ppm` ou `.pnm` | P6 binário, 8 bits, RGB | 3 |
| `.pam` | P7 com `DEPTH 3`, `MAXVAL 255`, `TUPLTYPE RGB` | 3 |
| `.pfm` | PF, RGB, float 32 bits little-endian, escala `-1.0000`, linhas de baixo para cima, valores `v / 255` | 3 |

No máximo 3 canais, como na ficha **[E]**; PAM RGBA não é gravado. A gravação é sempre de 8 bits
por canal (16 bits só em PNG, TIFF e PSD). O `.pnm` é uma extensão adicional do OpenPix Studio **[A]**.

## Radiance HDR **[E]**/**[P]**/**[A]**

Leitor e gravador próprios (`src/io/px_hdr.c`), a partir da especificação pública Radiance (Ward)
**[P]** e da ficha 05. O `.hdr`/`.pic` não passa mais pelo stb; o stb fica como alternativa só
para conteúdo HDR com extensão não reconhecida **[A]**.

Leitura:

- Cabeçalho textual: primeira linha `#?RADIANCE` (ou `#?RGBE`, aceita por compatibilidade
  **[A]**); linhas até a linha vazia; `FORMAT=` obrigatório, com `32-bit_rle_rgbe` (RGBE) ou
  `32-bit_rle_xyze` (XYZE); as demais linhas (`#`, `EXPOSURE=`, `PIXASPECT=`, ...) são ignoradas
  **[E]**. `EXPOSURE=` não altera os valores: não há correção de exposição nem de gama **[A]**.
- Linha de resolução: dois tokens `{+|-}{X|Y} n`, em qualquer ordem e com qualquer sinal (ex.:
  `-Y 512 +X 1024`); largura e altura vêm dos eixos X e Y, e sinais e ordem definem a varredura
  **[E]/[P]**. Linha malformada, lado zero ou acima de `PX_MAX_DIM` são erro. O arquivo é lido
  linha a linha, sem buffer da imagem além do raster de saída.
- Amostras de 4 bytes: `E = 0` é preto; nos demais, `canal = (m + 0,5) · 2^(E − 136)`
  **[E]/[P]**. RGBE já é RGB linear; XYZE passa pela matriz XYZ→RGB linear sRGB (D65) **[A]**.
  O valor linear final é limitado a 0..1 e arredondado para 8 bits (`v × 255 + 0,5`), sem gama
  **[A]**; o documento sai opaco (alfa 255).
- Varredura RLE novo (largura de 8 a 32767) quando começa com `02 02` e a contagem de dois bytes
  bate com o comprimento: cada componente (R, G, B, E) em separado, com contadores abaixo de 128
  para literais (1 a 128 bytes) e acima de 128 para repetições (1 a 127) **[E]/[P]**. Caso
  contrário, RLE antigo: o pixel `(1,1,1,n)` repete o anterior `n` vezes (o próprio marcador
  ocupa uma das repetições; marcadores seguidos encadeiam bytes altos, `n << 8`, `n << 16`, ...)
  **[E]/[P]**; dados crus também são aceitos. Larguras < 8 e > 32767 usam dados crus **[E]**.
- Contador zero, repetição ou literal além da varredura, marcador sem pixel anterior, cabeçalho
  sem `FORMAT=`/linha vazia, dados truncados e orçamento de memória são recusados com mensagem.

Gravação **[A]**:

- `#?RADIANCE`, comentário neutro `# OpenPix Studio`, `FORMAT=32-bit_rle_rgbe`, linha vazia e
  `-Y altura +X largura`; RLE novo para larguras 8..32767 e dados crus para larguras menores.
- Cada canal é `v / 255` em faixa linear (sem gama); o pixel é normalizado pelo canal máximo com
  fator 255,9999 **[E]**, com mantissas arredondadas **[A]** e expoente `e + 128`.
- Alfa é composto sobre branco; a barra de status avisa a perda de transparência e que o arquivo
  é RGBE de 8 bits por componente em faixa linear 0..1. A ida e volta pode variar ±1 ou ±2
  níveis de 8 bits por causa dos 8 bits de mantissa e do expoente comum.

## Pixar (PXR) **[E]**/**[P]**/**[A]**

Leitor e gravador próprios (`src/io/px_pxr.c`), a partir da especificação pública Pixar Image
Computer ("The Format of Stored Pictures") **[P]** e da ficha 05.

Leitura:

- Cabeçalho de 512 bytes, tabela de tiles de 0x200 a 0x400 (até 64 tiles, 8 bytes por tile:
  deslocamento e tamanho) e dados a partir de 0x400 **[E]/[P]**. A mágica 0xE880 é aceita como
  `80 E8 00 00` (valor 0x0000E880 little-endian, padrão público e arquivos conhecidos),
  `E8 80 00 00` (0xE880 big-endian) e `00 00 E8 80` **[A]**; a gravação usa `80 E8 00 00`.
  Versões aceitas: **0, 1 e 2** (a ficha registra a 1; a especificação pública cita a 0 e
  arquivos conhecidos usam 2); a gravação grava **1** **[E]/[A]**. Outras versões, mágicas,
  dimensões zero ou acima de `PX_MAX_DIM` e tiles fora de 1..dimensão são recusados.
- Campos little-endian em 0x1A0: altura (416), largura (418), altura do tile (420), largura do
  tile (422), máscara de canais (424), modo (426), tamanho de bloco (428) e modo de alfa (430)
  **[E]/[P]**. A tabela cabe 64 tiles; uma imagem que precise de mais tiles é recusada.
- Máscara no nibble baixo, não zero; bits R=8, G=4, B=2 e A=1 (RGB = 14), conforme os arquivos
  públicos conhecidos **[P]/[A]**. Canais presentes aparecem em ordem R, G, B, A. Só R replica
  em cinza; A ausente vale 255; o campo de modo de alfa é ignorado e o canal A é copiado como
  está, sem despremultiplar **[A]**.
- Modo: 0 = 8 bits codificado, 1 = 16 bits codificado, 2 = 8 bits despejado, 3 = 16 bits
  despejado — bit 0 marca raster de 16 bits e bit 1 invertido marca compressão **[E]**; modo
  acima de 3 é recusado. Amostras de 16 bits são palavras little-endian convertidas com
  `min(amostra >> 3, 255)` **[E]**; nesse caso a abertura marca `depth_reduced`.
- Tiles: cada tile ocupa exatamente largura×altura do tile; pixels além da borda direita ou
  inferior da imagem são decodificados e descartados **[P]/[A]**. A entrada (0, 0) é tile vazio
  (pixels zero; alfa zero se a máscara tiver alfa). Deslocamento não zero começa em 0x400 e
  deslocamento+tamanho precisam caber no arquivo. Em tiles despejados as amostras são
  intercaladas; truncamento é erro.
- RLE (tiles codificados): palavra de controle little-endian com opcode no nibble alto e
  contagem de 12 bits + 1. Opcode 0 = salto de alinhamento até o próximo bloco; 1 = literal de
  n pixels completos; 2 = n repetições (comprimento − 1 + pixel); 3 = um alfa fixo + n pixels de
  cor; 4 = um alfa fixo + n repetições de cor; opcodes acima de 4 são inválidos **[E]/[P]**.
  Para 16 bits codificado valem os mesmos pacotes com amostras de 2 bytes **[A]** (a
  especificação pública não confirma o RLE de 16 bits). Sobra de menos de 2 bytes no bloco e
  palavra zero levam ao bloco seguinte; pacote que excede o tile, opcode 3/4 sem canal alfa,
  truncamento e orçamento de memória são erro.

Gravação **[A]**:

- 8 bits RGB despejado, um tile do tamanho da imagem, máscara 14, modo 2, bloco 0x400 e
  descrição neutra `OpenPix Studio`; tabela com um ponteiro em 0x400; linhas cruas e arquivo
  completado com zeros até múltiplo de 0x400. Alfa é composto sobre branco e a barra de status
  avisa. O layout gravado (mágica `80 E8 00 00`, altura em 416, largura em 418, máscara 14, modo
  2 e pixels crus em 0x400) é o que leitores do padrão público esperam.
- Não grava 16 bits (fora do contrato da ficha) e não usa RLE. A extensão precisa ser `.pxr`.

## Cineon e DPX **[E]**/**[P]**/**[A]**

Leitor e gravador próprios (`src/io/px_cineon.c`), a partir das especificações públicas Kodak
Cineon e SMPTE ST 268 (DPX) **[P]** e da ficha 05.

Leitura — a variante e a ordem de bytes vêm da mágica, não da extensão **[E]**:

| Mágica (bytes) | Formato | Ordem |
| --- | --- | --- |
| `80 2A 5F D7` | Cineon | big-endian |
| `D7 5F 2A 80` | Cineon | little-endian |
| `SDPX` | DPX | big-endian |
| `XPDS` | DPX | little-endian |

- Cineon: cabeçalho genérico de 0x400 bytes; orientação em 192 (0xFF = 0), número de canais em
  193 (aceitos 1, 3 e 4), descritores de 28 bytes a partir de 196 (bits em 198, largura em 200,
  altura em 204), formato de dados em 680 (entrelaçamento 0 = pixel a pixel; sinal 0 = sem
  sinal; empacotamento 5/0 = método A, 6 = método B) e deslocamento dos dados em 4 (a partir de
  0x400) **[P]**. O `line_pad` do Cineon é ignorado **[A]**.
- DPX: cabeçalho de 0x800 bytes; orientação em 768 (0xFFFF = 0), número de elementos em 770,
  largura em 772, altura em 776; elemento 0 em 780 (sinal em +0, descritor em +20, bits em +23,
  empacotamento em +24, codificação em +26, deslocamento em +28, preenchimento de fim de linha
  em +32) **[P]**. Descritores aceitos: 6 (cinza), 50 (RGB) e 51 (RGBA); só o elemento 0 é lido;
  codificação diferente de 0 (RLE) é recusada. O deslocamento próprio do elemento substitui o
  do arquivo; os dados precisam começar em 0x800 ou depois.
- Profundidade: **10 ou 16 bits** por amostra **[E]**; outras são recusadas com mensagem. Com 10
  bits são três amostras por palavra de 32 bits, no método A (padding embaixo: bits 31..22,
  21..12 e 11..2) ou no método B (padding em cima: 29..20, 19..10 e 9..0); no DPX, empacotamento
  0/1 = A e 2 = B; no Cineon, 5/0 = A e 6 = B **[P]/[A]**. Com 16 bits são palavras de 2 bytes
  na ordem do arquivo, com empacotamento 0. Linhas de 16 bits são alinhadas a 32 bits, com
  alternativa sem alinhamento quando o arquivo é curto demais para o passo alinhado **[P]/[A]**.
  No DPX, o preenchimento de fim de linha (múltiplo de 4 bytes) é somado quando cabe no arquivo;
  caso contrário é ignorado (alguns gravadores escrevem lixo) **[A]**.
- Orientação 0 a 7 **[P]**: 0..3 espelham horizontal/verticalmente ou giram 180°, mantendo
  largura e altura; 4..7 transpõem ou giram 90° e trocam largura e altura. Código fora de 0..7
  é recusado.
- Conversão para RGBA8 **[A]**: 10 bits → `(v × 255 + 511) / 1023`; 16 bits → `(v × 255 + 32767)
  / 65535`; cinza replica em R, G e B; sem alfa, alfa 255. Não há curva log, referências de
  preto/branco nem conversão de cor. A ficha descreve um intermediário de 16 bits com escala até
  0x8000; o OpenPix Studio converte direto para 8 bits em faixa cheia. Arquivos de 16 bits marcam
  `depth_reduced`; os de 10 bits não marcam **[A]** (a frase da barra de status fala em 16
  bits). Data e título do cabeçalho não viram metadados do documento.
- Dimensões zero ou acima de `PX_MAX_DIM`, cabeçalho/raster truncado, offset inválido, sinal,
  descritor/canais/profundidade/empacotamento/entrelaçamento/codificação não suportados e
  orçamento de memória são recusados com mensagem explícita antes de alocar.

Gravação **[A]**:

- Sempre 3 canais RGB de **16 bits** por amostra (cada valor de 8 bits vira `v × 257`),
  big-endian, linhas alinhadas a 32 bits; alfa é composto sobre branco e a barra de status avisa.
- `.cin` → Cineon de 16 bits: mágica `80 2A 5F D7`, cabeçalho de 0x800 bytes (0x400 genérico +
  0x400 indústria), imagem em 0x800, 3 canais, `packing = 0`, versão `V4.5`; data e hora em UTC
  (ASCII `yyyy:mm:dd:` e `hh:mm:ss`), rótulo e dispositivo `OpenPix Studio`; primárias sRGB/D65,
  `max_data = 65535` e `max_quantity = 1`.
- `.dpx` → DPX 2.0: mágica `SDPX`, versão `V2.0`, cabeçalho de 0x800 bytes (1664 genérico + 384
  indústria), elemento 0 RGB de 16 bits (descritor 50, `packing` 0, sem RLE, dados em 0x800),
  proporção 1:1; data e hora em UTC (`yyyy:mm:dd:hh:mm:ssZ`), criador e projeto `OpenPix Studio`.
- A ficha exige 16 bits e 3 ou 11 canais e fala em título 8BIM; o OpenPix Studio grava 16 bits e 3
  canais com texto neutro (data/hora UTC e `OpenPix Studio`), sem bloco 8BIM **[A]**. A extensão
  precisa corresponder ao formato escolhido (`.cin` para Cineon, `.dpx` para DPX). A gravação é
  sempre de 16 bits por amostra; a opção de profundidade do diálogo continua valendo apenas para
  PNG, TIFF e PSD.

## Exportação **[A]**

| Formato | Regra |
| --- | --- |
| PNG | RGBA, com transparência |
| JPEG | qualidade 1..100 (padrão 90); transparência composta sobre branco |
| BMP | RGBA de 32 bits |
| TGA | RGBA, compressão RLE |
| TIFF | RGBA de 8 bits, sem compressão (ver acima) |
| PSD | camadas, grupos e máscaras, RGB de 8 bits em RLE, mais a composta ([ficha 28](28-psd-em-camadas.md)) |
| PCX | 24 bits RGB, versão 5, RLE (ver acima) |
| WBMP | 1 bit, tipo 0, limiar de luminância (ver acima) |
| PNM/PAM/PFM | P4/P5/P6/P7/PF conforme a extensão; no máximo 3 canais |
| Radiance HDR | RGBE com RLE novo (larguras 8..32767), faixa linear 0..1 (ver acima) |
| Pixar | 8 bits RGB, um tile, sem compressão (ver acima) |
| Cineon | 16 bits RGB big-endian, 3 canais (ver acima) |
| DPX | 16 bits RGB big-endian, 3 canais (ver acima) |

A exportação usa a composição das camadas visíveis (o PSD leva as camadas). O formato é escolhido
pela extensão. Os formatos sem canal alfa (JPEG, PCX, WBMP, PNM/PAM/PFM, Radiance HDR, Pixar e
Cineon/DPX) compõem a transparência sobre branco; a barra de status avisa quando a transparência
ou a cor foi perdida.

## Caminhos **[A]**

Caminhos são UTF-8 dentro do programa; no Windows a abertura de arquivo converte para UTF-16, para
aceitar nomes com acentos.

## PSD em camadas

Leitura e gravação próprias desde a 0.17, a partir da especificação pública do formato
**[P]**: ver [ficha 28](28-psd-em-camadas.md).

## Fontes de análise para formatos de terceiros **[E]**

A ficha de fase A `knowledge-base/spec/05-codecs-e-formatos.md` está **filtrada** (fase B completa
em 09/12/2026, F-0034 a F-0049) e reúne fatos observados na análise estática do produto de
referência para os formatos que a leva 6 prevê:

| Formato | O que a ficha traz | Extensões |
| --- | --- | --- |
| PCX | cabeçalho de 128 bytes, RLE de varredura, 1/2/4/8 bits indexados | `.pcx` |
| WBMP | base 128, bitmap de 1 bit empacotado por linha, polaridade | `.wbmp` |
| PNM, PAM e PFM | variantes P1–P7 e PF/Pf, cinza e RGB, 8/16/32 bits, ordem de bytes | `.pbm`, `.pgm`, `.ppm`, `.pam`, `.pfm` |
| Radiance HDR | `#?RADIANCE`, `FORMAT=`, RGBE e RLE por componente | `.pic`, `.hdr` |
| Pixar | mágica, versão, tabela de tiles, 8/16 bits | `.pxr` |
| Cineon e DPX | duas variantes de cabeçalho, 10 bits em três amostras por palavra | `.cin`, `.dpx` |
| Importação GIF/ICO/DIB | fora do contrato por falta de evidência (usar a especificação pública e o leitor já embarcado) | `.gif`, `.ico`, `.dib` |

PCX, WBMP, PNM/PAM/PFM, Radiance HDR, Pixar e Cineon/DPX foram implementados (leitura e
gravação) a partir desta ficha e das especificações públicas. Radiance HDR, Pixar e Cineon/DPX
deixam de aparecer como pendência.

Cada item da ficha tem marcador `[E]` e cita a faixa `F%06d` da revisão semântica do módulo. Os
limites da ficha (nenhum formato foi lido com arquivo real; pontos sem evidência) valem para
qualquer uso: um item **[E]** aqui é contrato observado na análise, não garantia de comportamento
do produto original.
