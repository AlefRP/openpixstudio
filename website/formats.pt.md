---
description: >-
  Formatos que o OpenPix Studio lê e grava: os projetos .opx, PSD e PSB com camadas, PNG, JPEG, TIFF, HDR e DPX, com gerenciamento de cor em sRGB.
---

# Formatos de arquivo

## Projetos

Os projetos do OpenPix Studio usam a extensão `.opx` e são gravados de forma **atômica**: uma falha
ao salvar nunca destrói o arquivo anterior. O formato tem versões — a 2 acrescentou máscaras e
texto, a 3 grupos e ajustes, a 4 recorte, camadas de preenchimento, guias e canais, a 5
bibliotecas e degradês, a 6 ajustes com mais de oito parâmetros, a 7 estilos de camada, a 8
caminhos de forma e a 9 objetos inteligentes.

Projetos `.phx` antigos ainda abrem, e são salvos como `.opx`.

## Importar

PNG, JPEG, BMP, TGA, GIF, HDR, TIFF, PCX, WBMP, PNM/PAM/PFM, Pixar, Cineon/DPX e PSD/PSB.

PSD e PSB entram **com as camadas**: posição, nome, opacidade, visibilidade, modo de mesclagem
(27 chaves), recorte, bloqueio, máscaras de camada, grupos até 64 níveis, camadas de cor
sólida, máscaras vetoriais e canais alfa nomeados. RGB e tons de cinza são aceitos em 8 ou 16
bits por canal (16 é reduzido a 8), comprimidos em RAW, RLE, ZIP ou ZIP com predição
horizontal.

O arquivo é recusado com mensagem, em vez de abrir pela metade, quando a assinatura ou a
versão são inválidas, quando o modo é CMYK, Lab, indexado, bitmap, duotone ou multicanal, em 1
ou 32 bits, ou quando um lado passa de 20000 px. Camadas de ajuste, preenchimentos de degradê
e padrão sem pixels e máscaras de grupo são contados no relatório e ficam de fora.

Um **perfil ICC** encontrado no arquivo é convertido para sRGB na abertura, e a barra de
status diz isso.

## Exportar

PNG, JPEG, BMP, TGA, TIFF, PSD em camadas, PCX, WBMP, PNM/PAM/PFM, HDR, Pixar, Cineon e DPX.

Exportar em PSD grava a versão 1, RGB, 8 bits, com as camadas em RLE e uma composta que os
outros programas leem. Texto, preenchimentos e formas são gravados como pixels — o arquivo não
leva a origem editável. Estilos de camada são incorporados a uma cópia dos pixels, o que deixa
o documento aberto intacto. Camadas de ajuste ficam de fora, já que a composta mostra o efeito.

Salvar em PSD é **exportar**: o projeto `.opx` continua sendo o formato completo, e o
documento não passa a apontar para o `.psd`.

## Cor

Os pixels são RGBA8 com alfa não premultiplicado, e o espaço de trabalho é sRGB. Editar em 16
bits por canal ainda não existe — arquivos de 16 bits são lidos e reduzidos a 8.
