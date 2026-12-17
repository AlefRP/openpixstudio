---
description: >-
  Como usar o OpenPix Studio: a área de trabalho, as ferramentas, camadas, grupos e máscaras, seleções, ajustes e filtros, transformação, texto e histórico.
---

# Guia de uso

O OpenPix Studio abre uma foto, um PSD com camadas ou uma tela em branco, e guarda o que você
faz como camadas, máscaras e passos de histórico que dá para percorrer de volta. Esta página
passa pela janela, pelas ferramentas e pelas operações, e termina com algumas tarefas
completas.

<figure class="op-figure" markdown>
<img class="op-figure__dark" src="../img/app-dark.png" width="1200" height="750" alt="O espaço de trabalho do OpenPix Studio: ferramentas à esquerda, opções da ferramenta sob a barra de título, o documento no meio e o painel Studio à direita." loading="lazy">
<img class="op-figure__light" src="../img/app-light.png" width="1200" height="750" alt="O espaço de trabalho do OpenPix Studio: ferramentas à esquerda, opções da ferramenta sob a barra de título, o documento no meio e o painel Studio à direita." loading="lazy">
<figcaption>O mesmo espaço de trabalho nos temas Tinta e Papel. O documento sempre fica sobre a superfície mais escura do tema, para a imagem vir antes da interface.</figcaption>
</figure>

## Primeiros passos

1. **Abra alguma coisa.** *Arquivo → Abrir imagem* lê PNG, JPEG, TIFF, PSD e o resto dos
   [formatos suportados](formats.md); *Arquivo → Novo* começa uma tela em branco. Cada arquivo
   ganha a sua aba, e um PSD chega com as camadas inteiras.
2. **Preserve o original.** Duplique a camada antes de pintar nela. A cópia é o que você
   edita; a camada de baixo é a comparação, e para onde você volta.
3. **Mude alguma coisa.** Escolha uma ferramenta na caixa (ou aperte a letra dela), ajuste-a
   na faixa de opções sob a barra de título, e trabalhe na tela. Ajustes e filtros ficam nos
   próprios menus e mostram a prévia antes de confirmar.
4. **Volte quando precisar.** Cada gesto confirmado é um passo de histórico. O painel de
   histórico anda para frente e para trás neles, e uma operação que não passa na validação
   deixa o documento exatamente como estava.
5. **Salve, ou exporte.** *Salvar projeto* grava um `.opx` que guarda as camadas, as máscaras
   e os ajustes, para você reabrir o trabalho. *Exportar* grava a imagem pronta — PNG, JPEG,
   TIFF ou um PSD com camadas — sem mudar para onde o projeto aponta.

## O espaço de trabalho

A janela tem **barra de título integrada** no Windows e no Linux (o macOS mantém a moldura e a
barra de menus nativas), a **caixa de ferramentas** à esquerda, a faixa de **opções da
ferramenta** sob a barra de título, **documentos em abas** no meio e o painel **Estúdio** à
direita, com cores, camadas, canais, histórico e navegador.

Os painéis podem ser redimensionados ou flutuar, e o tema e a disposição ficam salvos entre
sessões. Os dois temas — **Tinta** e **Papel** — usam o mesmo esquema de cores, invertido.

## Ferramentas

Pressione uma letra para escolher a ferramenta e pressione de novo para alternar dentro do
grupo:

| Tecla | Grupo |
| --- | --- |
| `V` | Mover |
| `M` | Seleção retangular e elíptica |
| `L` | Laço, laço poligonal, laço magnético |
| `W` | Seleção rápida, varinha mágica |
| `C` | Cortar |
| `I` | Conta-gotas |
| `B` | Pincel, lápis, substituição de cor |
| `E` | Borracha, borracha de fundo, borracha mágica |
| `G` | Balde, degradê |
| `S` | Carimbo, carimbo de padrão |
| `P` | Caneta, seleção direta |
| `T` | Texto |
| `U` | Formas: retângulo, elipse, linha e polígono |
| `H` | Mão |
| `Z` | Zoom |

A recuperação (pincel de recuperação para manchas, pincel de recuperação, correção, olhos
vermelhos), o pincel do histórico, desfoque/nitidez/borrar e superexposição/subexposição/
esponja ficam nos próprios grupos da caixa de ferramentas.

Outras teclas: **Espaço** move a vista, **X** troca as cores de frente e de fundo, **D**
devolve as cores padrão e **Ctrl+Shift+P** abre a paleta de comandos.

## Camadas, grupos e máscaras

As camadas têm opacidade, um dos 27 modos de mesclagem, visibilidade e bloqueio, e podem ser
duplicadas, reordenadas, fundidas e deslocadas. Dá para agrupar, desagrupar e mover camadas
entre grupos, com até 64 níveis.

As **camadas de ajuste** são não destrutivas: guardam os parâmetros, aceitam máscara e são
avaliadas quando o documento é composto, então podem ser reabertas e mudadas quando quiser.

As máscaras vêm em mais de uma forma: **máscara de camada** (revelar tudo, ocultar tudo ou a
partir da seleção — depois invertida, preenchida, ativada, desativada, carregada como seleção,
aplicada ou excluída), **máscara de recorte**, que prende a camada à de baixo, e **máscara
rápida**, para pintar uma seleção.

## Seleções

Retângulo, elipse, laço, laço poligonal, laço magnético, seleção rápida e varinha mágica,
todas com as operações de combinação (nova, somar, subtrair, interseção). **Seleção →
Modificar** acrescenta difusão, expandir, contrair e borda. Uma seleção pode ser salva num
canal alfa e carregada de volta, e pode ser transformada sozinha, sem tocar nos pixels.

## Ajustes e filtros

São 81 — 24 ajustes e 57 filtros — cada um com prévia ao vivo: curvas, níveis por canal,
exposição, vibratilidade, equilíbrio de cores, preto e branco, filtro de fotos, temperatura,
mapa de degradê, tons e contraste automáticos, desfoque de movimento, mediana, passa-alta,
brilho difuso, pintura a óleo, vinheta, redemoinho, pinçar, ondas, nuvens, mínimo/máximo e as
famílias de desfoque, ruído, pixelização, distorção, renderização, estilização e vídeo.

## Transformar e texto

**Ctrl+T** transforma a camada ativa: escala, proporções vinculadas, rotação arbitrária,
deslocamento, inclinar, distorcer e perspectiva. A transparência e os pixels fora da tela são
preservados, e confirmar o gesto registra uma edição reversível.

O **texto** (`T`) continua editável: a camada guarda o conteúdo, a fonte instalada, o tamanho,
negrito/itálico, a cor e o alinhamento, e pode ser reaberta depois. Para pintar sobre ela, use
Camada → Rasterizar.

Os **objetos inteligentes** guardam a origem: transforme quantas vezes quiser sem acumular
perda, substitua o conteúdo ou exporte o original.

## Histórico, ações e lote

Todo gesto confirmado vira um estado do histórico, e uma falha validada deixa o documento
intacto. O painel de histórico anda para a frente e para trás nesses estados.

As **ações** gravam uma sequência de operações — ajustes, filtros e mudanças de tamanho
confirmados num diálogo — que você edita como JSON (o mesmo formato dos roteiros da linha de
comando) e repete em outro documento, ou numa pasta inteira com o **Lote**.

## Tarefas comuns

### Separar um objeto do fundo

1. Pegue a seleção rápida ou a varinha mágica (`W`) e passe sobre o objeto. Os operadores de
   combinação, na faixa de opções, somam à seleção ou tiram dela onde passou do ponto.
2. *Seleção → Refinar seleção* trabalha a borda: difusão, expandir ou contrair, para o
   recorte não parecer um recorte.
3. Transforme a seleção em **máscara de camada**, em vez de apagar. Os pixels continuam onde
   estão, escondidos pela máscara, e pintar de branco ou preto na máscara traz de volta ou
   esconde mais — a qualquer momento, inclusive amanhã.

### Corrigir cor sem destruir

1. Acrescente uma **camada de ajuste** — curvas, níveis, matiz e saturação, equilíbrio de cor
   — em vez de aplicar o ajuste nos pixels.
2. Ela guarda os parâmetros. *Camada → Editar camada de ajuste* reabre o mesmo diálogo com os
   valores que você pôs, quantos passos depois for.
3. Pinte na máscara dela para decidir onde ela vale, e use *Camada → Criar máscara de
   recorte* para confiná-la à camada logo abaixo, em vez de toda a pilha.

### Entregar o arquivo para outra pessoa

- Guarde a sua cópia em `.opx`: é o único formato que leva tudo o que o projeto sabe, os
  ajustes de histórico inclusive.
- Quem precisa das camadas recebe um **PSD**: *Exportar* grava versão 1, RGB, 8 bits, com um
  composto que os outros programas leem. Texto, preenchimentos e formas saem como pixels — o
  arquivo não carrega a origem editável.
- Quem precisa de uma imagem recebe **PNG** (bordas nítidas, transparência) ou **JPEG**
  (fotos).

!!! note "Exportar não é salvar"

    O projeto continua apontando para o `.opx`, então o próximo *Salvar* não sobrescreve o que
    você exportou, e o documento não passa a apontar para o `.psd`.

### Repetir a mesma edição numa pasta

1. *Arquivo → Automatizar → Ações* grava uma sequência de operações — ajustes, filtros,
   mudanças de tamanho confirmadas num diálogo.
2. A gravação é JSON, e dá para editar à mão. É o mesmo formato que a linha de comando lê.
3. O **lote** repete numa pasta a partir da janela; o `openpixstudio-cli batch` faz o mesmo
   sem abrir nenhuma. Veja a [linha de comando](cli.md).

## Onde ficam as preferências

Temas, disposição, amostras e preferências são guardados por usuário pelo próprio armazenamento
do Qt. Builds, ambiente Python, pacotes e capturas são gravados fora da árvore fonte, na área
de cache de cada sistema.
