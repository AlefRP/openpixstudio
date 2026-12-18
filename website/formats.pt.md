---
description: >-
  Formatos que o OpenPix Studio lê e grava: seus projetos .opx, PSD e PSB com camadas, PNG,
  JPEG, TIFF, HDR e DPX, paletas e tabelas .cube, com gerenciamento de cor sRGB.
---

# Formatos de arquivo

Dezoito formatos abrem e quinze deles gravam. A diferença importa num ponto: o projeto é o
único arquivo que guarda tudo — as camadas, as máscaras, o texto que ainda se edita — e todo o
resto é uma imagem achatada ou um formato que deixa algo para trás no caminho.

## O que abre, o que grava

| Formato | Extensão | Abre | Grava | |
| --- | --- | :-: | :-: | --- |
| Projeto | `.opx` | ● | ● | Tudo o que o documento tem |
| Photoshop | `.psd` | ● | ● | Abre com camadas; grava achatado em pixels |
| Documento grande | `.psb` | ● | — | Abre com camadas |
| PNG | `.png` | ● | ● | 8 ou 16 bits, com alfa |
| JPEG | `.jpg`, `.jpeg` | ● | ● | A qualidade é sua |
| TIFF | `.tif`, `.tiff` | ● | ● | 8 ou 16 bits |
| GIF | `.gif` | ● | — | Primeiro quadro |
| BMP | `.bmp` | ● | ● | |
| Targa | `.tga` | ● | ● | |
| PCX | `.pcx` | ● | ● | |
| Radiance HDR | `.hdr`, `.pic` | ● | ● | Alta faixa dinâmica |
| Pixar | `.pxr` | ● | ● | |
| Cineon | `.cin` | ● | ● | Digitalização de filme |
| DPX | `.dpx` | ● | ● | Cinema e vídeo |
| Netpbm | `.pbm`, `.pgm`, `.ppm`, `.pnm`, `.pam` | ● | ● | |
| Portable float | `.pfm` | ● | ● | Ponto flutuante |
| WBMP | `.wbmp` | ● | ● | Um bit |
| Projetos antigos | `.apx`, `.phx` | ● | — | Gravados de volta como `.opx` |

## Projetos

Um projeto é gravado **atomicamente**: o arquivo novo está completo antes de tomar o lugar do
antigo, então uma queda ou um disco cheio nunca custam a versão que você tinha.

O formato é versionado, e cada versão trouxe algo:

| Versão | O que trouxe |
| --- | --- |
| 1 | Camadas de pixels e a seleção |
| 2 | Máscara por camada, e a origem de uma camada de texto |
| 3 | Grupos e camadas de ajuste |
| 4 | Máscaras de recorte, camadas de preenchimento, guias e canais alfa |
| 5 | Degradês com várias paradas, e preenchimento de padrão |
| 6 | Camadas de ajuste com mais de oito ajustes |
| 7 | Estilos de camada |
| 8 | Os traçados das camadas de forma |
| 9 | Objetos inteligentes, com seus cantos e o original |

A gravação usa a **versão mais antiga capaz de conter o documento**, para que um projeto simples
ainda abra numa versão anterior do programa. Arquivos escritos sob os dois nomes anteriores
deste programa também abrem, e são gravados de volta como `.opx`.

## PSD e PSB

PSD e PSB entram **com as camadas**: posição, nome, opacidade, visibilidade, modo de mistura
(27 chaves), recorte, bloqueio, máscaras de camada, grupos até 64 níveis, camadas de cor sólida,
máscaras vetoriais e canais alfa nomeados. RGB e tons de cinza são aceitos a 8 ou 16 bits por
canal (16 é reduzido a 8), comprimidos como RAW, RLE, ZIP ou ZIP com previsão horizontal.

Um arquivo é recusado com uma mensagem, em vez de aberto pela metade, quando a assinatura ou a
versão é inválida, quando o modo é CMYK, Lab, indexado, bitmap, duotone ou multicanal, a 1 ou 32
bits, ou quando um lado passa de 20000 px. Camadas de ajuste, preenchimentos de degradê e de
padrão sem pixels, e máscaras de grupo são contados no relatório e deixados de fora.

Exportar para PSD grava a versão 1, RGB, com as camadas em RLE e uma composição que os outros
programas leem — 8 bits por canal, ou 16 quando você pedir. Texto, preenchimentos e formas são
gravados como pixels: o arquivo não leva a origem editável. Estilos de camada são assados numa
cópia dos pixels, o que deixa o documento aberto intacto. Camadas de ajuste ficam de fora, já que
a composição mostra o efeito delas.

!!! note "Gravar em PSD é exportar"

    O projeto `.opx` continua sendo o formato completo, e o documento não passa a apontar para o
    `.psd`. Se você editar o PSD e gravar de novo, está exportando de novo.

## Paletas e tabelas de cor

| Arquivo | Extensão | O que é |
| --- | --- | --- |
| Amostras | `.aco`, `.ase` | Paletas de cores, lidas e gravadas |
| Tabela de consulta | `.cube` | Uma LUT 1D ou 3D, aplicada como correção |

Um arquivo `.aco` carrega as cores no espaço em que foi escrito — RGB, HSB, CMYK, Lab ou tons de
cinza — e cada uma é convertida na entrada. Um `.cube` é carregado pelo ajuste **Consulta de
cores**, então uma correção feita em outro lugar se aplica aqui.

## Cor

Os pixels são RGBA8 com alfa não premultiplicado, e o espaço de trabalho é sRGB. Um **perfil
ICC** encontrado num arquivo é convertido para sRGB quando o documento abre, e a barra de estado
diz isso.

Editar a 16 bits por canal ainda não existe: um arquivo de 16 bits é lido e reduzido a 8. A
profundidade que você ainda escolhe é a do arquivo que grava — `--depth 16` na
[linha de comando](cli.md), para `.png`, `.tif` e `.psd`.
