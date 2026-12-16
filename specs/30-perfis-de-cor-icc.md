# 30 — Perfis de cor ICC na abertura

Leva 6, parte C, do mapa de lacunas. Uma foto em Adobe RGB, Display P3 ou ProPhoto guarda
números que, lidos como sRGB, ficam desbotados ou com a cor errada. O OpenPix Studio trabalha em
sRGB (pixels RGBA8, ver `AGENTS.md`); esta ficha converte para sRGB, na abertura, as imagens
que trazem um perfil ICC embutido. Leitor e conversão próprios (`src/core/px_icc.c`), escritos
a partir da especificação pública ICC.1 (International Color Consortium, versões 2 e 4) e
IEC 61966-2-1 (sRGB) **[P]**. As escolhas de quando converter e do que fazer com o que não se
converte são decisão própria **[A]**.

## Perfis aceitos **[P]**

| Item | Aceito |
| --- | --- |
| RGB de matriz e curvas | espaço `RGB `, conexão `XYZ `, colorantes `rXYZ`/`gXYZ`/`bXYZ` e curvas `rTRC`/`gTRC`/`bTRC` (monitores, câmeras, Adobe RGB, Display P3, ProPhoto) |
| Tons de cinza | espaço `GRAY` com `kTRC`; conexão `XYZ ` (a curva dá a luminância) ou `Lab ` (a curva dá L*/100) |
| Curvas | `curv` vazia (identidade), com uma gama (u8Fixed8) ou com tabela de 2 a 65536 entradas (interpolação linear); `para` funções 0 a 4 |
| Nome | `desc` (versão 2, ASCII) ou `mluc` (versão 4, UTF-16; o registro em inglês, ou o primeiro) |
| Tamanho | até 16 MB por perfil; o perfil comprimido de um PNG até 4 MB descomprimido |

Sem conversão, com a nota na barra de status: CMYK, Lab, perfis só com tabelas (`A2B0`),
de dispositivo de saída sem matriz e de ligação. Perfil danificado (cabeçalho sem `acsp`,
tamanho declarado maior que os bytes, etiqueta fora do perfil, curva ou matriz inválida,
matriz sem inversa) é ignorado com aviso; a imagem abre como está.

## Onde o perfil é lido **[P]**

| Formato | Onde |
| --- | --- |
| PNG | bloco `iCCP` (antes do primeiro `IDAT`; compressão zlib) |
| JPEG | segmentos APP2 `ICC_PROFILE` (antes do início dos dados), juntados pela ordem declarada; faltando um pedaço, o perfil é ignorado |
| TIFF | etiqueta 34675 da primeira imagem |
| PSD/PSB | recurso 1039 |

## Conversão **[A]**

| Item | Regra |
| --- | --- |
| Caminho | curva do perfil → RGB linear → XYZ D50 (matriz do perfil) → sRGB linear (inversa da matriz sRGB adaptada a D50 por Bradford) → curva sRGB |
| Intenção | colorimétrica relativa, sem compensação do ponto preto: cores fora do sRGB são cortadas no limite do canal |
| sRGB | perfil com a matriz a menos de 0,003 da do sRGB e curvas a menos de meio nível de 8 bits da curva sRGB não muda nada (câmeras gravam sRGB com tabelas de 1024 entradas) |
| Cinza | a curva do perfil e depois a curva sRGB, igual nos três canais |
| Precisão | curvas de entrada em tabelas de 256 valores por canal; saída por tabela de 16385 passos da curva sRGB |
| Alfa | não muda (não premultiplicado) |
| Documento | todas as camadas de pixels; camadas de preenchimento e de forma têm as cores (cor, segunda cor e paradas do degradê) convertidas e os pixels gerados de novo. Máscaras e canais alfa não são cor e não mudam |
| Histórico | a conversão faz parte da abertura: o documento já nasce em sRGB, sem estado “desfazer conversão” |
| Exportação | os arquivos gravados não levam perfil: sem perfil, os leitores assumem sRGB, que é o que os pixels são |

## Interface e automação **[A]**

| Item | Regra |
| --- | --- |
| Abrir e Colocar | a barra de status acrescenta “Perfil de cor “Adobe RGB (1998)” convertido para sRGB.”, ou “… não convertido (tipo sem suporte): as cores entram como estão.”, ou “Perfil de cor danificado ignorado…”. sRGB e imagens sem perfil não dizem nada |
| Automação | `doc.open`, `info`, `convert`, `run` e `batch` convertem do mesmo jeito; a frase aparece no `status` do resultado de `doc.open` |

## Fronteira

| Peça | Papel |
| --- | --- |
| `src/core/px_icc.{h,c}` | `PxIcc`, `px_icc_parse`, `px_icc_curve_eval`, `px_icc_is_srgb`, `px_icc_convert_color`, `px_icc_convert_raster`, `px_icc_apply_embedded`, `PxColorReport`, `px_color_report_text` |
| `src/io/px_image.c` | `px_image_embedded_icc` (PNG/JPEG), `px_image_load_color`; o arquivo é lido uma vez e decodificado da memória |
| `src/io/px_tiff.c` | etiqueta 34675, `px_tiff_load_color` |
| `src/io/px_psd.c` | recurso 1039; `PxPsdReport.color` entra em `px_psd_report_text` |
| `src/io/px_io.c` | `px_io_open_noted` devolve a frase do perfil |
| ABI | sem função nova |

## Verificação

- `tests/test_icc.c` (176 verificações): curvas `curv`/`para` 0–4 e tabela; leitura com nome
  `desc` e `mluc`; sRGB reconhecido (paramétrico e em tabela de 1024 entradas) e gama 2,2 não;
  tabela de 1024 entradas igual à gama paramétrica (diferença ≤ 1); conversão de Adobe RGB e
  Display P3 igual aos valores do LittleCMS 2 (diferença ≤ 1); cinza com conexão XYZ (valores
  do LittleCMS) e Lab; CMYK e perfil só com tabelas sem suporte, com o nome; sete perfis
  danificados e 3000 perfis com bytes trocados (recusa ou conversão sem queda); PNG com `iCCP`
  (e `iCCP` depois do `IDAT` ignorado), JPEG com o perfil em dois APP2 fora de ordem (e com um
  pedaço faltando), TIFF montado à mão com a etiqueta (e com a etiqueta apontando para fora),
  PSD com o recurso; cores de preenchimento convertidas; documento sem perfil ou com sRGB sem
  mudança.
- `tests/test_qt_ui.py::test_open_png_with_icc_profile_converts_to_srgb`: PNG gravado pelo Qt
  com o espaço Adobe RGB (perfil versão 4 do próprio Qt) abre pela janela convertido; os pixels
  ficam a até 2 níveis da conversão do próprio Qt (`QImage.convertedToColorSpace`), e a barra de
  status diz que houve conversão; o mesmo PNG sem perfil abre sem mudança.
- Conferência independente com o LittleCMS 2 (Pillow 13, ambiente à parte, fora do projeto):
  grade de 4096 cores com perfis Adobe RGB, Display P3 (versão 4, curva paramétrica), ProPhoto,
  curva em tabela e cinza, gravada em PNG, TIFF e JPEG pelo Pillow; PNG e TIFF convertidos pelo
  OpenPix Studio diferem do LittleCMS em até 1 nível (a conversão muda até 170 níveis). No JPEG, com a
  mesma decodificação dos dois lados, também até 1 nível (os decodificadores JPEG diferem entre
  si). PSD gravado pelo psd-tools com o recurso 1039: até 1 nível. Perfil sRGB: imagem idêntica.

## Limitações

- Perfis de tabela (`A2B0`/`B2A0`, comuns em CMYK e em perfis de impressora) não são aplicados;
  o espaço de trabalho é só sRGB (sem Adobe RGB ou P3 como espaço do documento) e as cores fora
  do sRGB são cortadas.
- O perfil do monitor não é usado na tela: o OpenPix Studio mostra sRGB como está.
- WebP, HEIF e AVIF não são lidos (sem decodificador embutido); GIF, BMP e TGA não têm perfil.
- 16 bits por canal continuam reduzidos a 8 antes da conversão.
