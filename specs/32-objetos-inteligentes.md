# 32 — Objetos inteligentes

Leva 7, parte B, do mapa de lacunas. Escalar, girar e distorcer uma camada várias vezes sem
perder qualidade, porque cada transformação parte do conteúdo original. Decisão própria
**[A]**, sobre a transformação por quatro cantos (ficha 17) e o formato `.opx` (ficha 09).

## Modelo **[A]**

| Item | Regra |
| --- | --- |
| O que guarda | a camada de pixels guarda, além dos pixels, o **original** (raster RGBA8, imutável, com contagem de referências) e os **quatro cantos** dele nas coordenadas do raster da camada (sup. esq., sup. dir., inf. dir., inf. esq., em `double`) |
| Pixels | sempre o original levado aos cantos pela transformação projetiva (`px_raster_warp`, bilinear com alfa pré-multiplicado); fora dos cantos, transparente |
| Histórico | estados compartilham o mesmo objeto (cópia na escrita): converter ou transformar não copia o original |
| Onde vale | só em camadas de pixels sem texto; grupo, ajuste e preenchimento não viram objeto inteligente |
| Proteção | pintura, preenchimento, ajustes, filtros, Liquefazer, conteúdo, recortar e aplicar máscara recusam até rasterizar (como no texto). Mover, opacidade, modo, máscara de camada, estilos e recorte valem normalmente |

## Operações **[A]**

| Operação | Regra |
| --- | --- |
| Converter em objeto inteligente | o retângulo com conteúdo (alfa > 0) vira o original; os pixels não mudam. Camada vazia, texto (rasterize antes) ou bloqueada recusam. Um estado: “Converter em objeto inteligente” |
| Transformar (diálogo, alças, inclinar, distorcer, perspectiva) | o retângulo atual da camada vai para os cantos pedidos; os cantos do original seguem a mesma homografia e os pixels são gerados de novo do original. Identidade não grava nada; quadrilátero cruzado ou além do horizonte recusa sem mudar nada. A máscara é levada como numa camada comum e recortada ao novo retângulo |
| Tamanho da imagem | os cantos são escalados e os pixels gerados do original (não reamostrados); a camada inteira fica, mesmo fora da tela. Se o resultado passar dos limites, ela vira camada comum e segue o caminho normal |
| Girar e espelhar (imagem ou camada) | pixels girados/espelhados exatamente, cantos junto |
| Cortar a tela | o objeto inteligente só muda de posição: o que sai da tela continua guardado |
| Substituir conteúdo… | a imagem do arquivo (achatada) vira o original, **centrada onde estava o anterior e com a mesma escala, rotação e perspectiva** (como colocar a nova imagem no lugar da antiga). Se isso não couber na perspectiva atual, ocupa os mesmos cantos. Um estado: “Substituir conteúdo” |
| Exportar conteúdo… | grava o original (PNG, JPEG, TIFF, BMP, TGA ou PSD, pela extensão); o documento não muda |
| Rasterizar | Camada › Rasterizar camada: os pixels ficam, o original sai |
| Mesclar, achatar, estilo rasterizado | o resultado é camada comum |

**Sem perda acumulada:** reduzir a um quarto e voltar ao tamanho dá o original idêntico
(diferença 0); a mesma sequência numa camada comum perde o detalhe fino (o teste nativo mede
mais de 60 níveis de diferença num xadrez de 1 pixel).

## Interface **[A]**

| Peça | Regra |
| --- | --- |
| Menu | Camada › Objeto inteligente: Converter em objeto inteligente, Substituir conteúdo…, Exportar conteúdo… (habilitados conforme a camada ativa) |
| Menu de contexto | no painel Camadas: Converter (camada de pixels) ou Substituir/Exportar/Rasterizar (objeto inteligente) |
| Painel Camadas | selo “· inteligente”; a dica mostra o tamanho do original |
| Ações | converter e substituir conteúdo são gravados (`layer.to_smart`, `smart.replace` com o caminho absoluto) |

## Automação e ABI

| Comando | Parâmetros | Resultado |
| --- | --- | --- |
| `layer.to_smart` | — | converte a camada ativa |
| `smart.replace` | `path` (imagem ou projeto, achatado) | `bounds` e `size` do original |
| `smart.export` | `path` (extensão de exportação) | `path` |

`doc.inspect` traz `smart` por camada. Estado da ponte por camada: `smart`, `smart_size`
`[largura, altura]` e `smart_quad` (oito números, cantos no documento). ABI nova, sem mudar a
versão: `qx_layer_to_smart`, `qx_smart_replace(path)`, `qx_smart_export(path)`.

## Arquivo

`.opx` versão 9 ([ficha 09](09-formatos-de-arquivo.md)): depois dos campos da versão 8, um
`u8` por camada diz se há objeto inteligente; se houver, os 8 cantos em `f64`, largura e altura
do original (`u32`) e o original em PNG. A leitura confere cantos finitos dentro da faixa,
dimensões até 20000, orçamento de memória e que a camada seja de pixels sem texto. Projetos sem
objeto inteligente continuam na versão mais antiga possível. No PSD gravado, o objeto
inteligente vai como camada de pixels (contado no relatório).

## Fronteira

| Peça | Papel |
| --- | --- |
| `src/core/px_smart.*` | `PxSmart` (original + cantos), cantos levados por uma afim, geração pela homografia |
| `src/core/px_document.c` | cópia/liberação, impressão digital, cortar, tamanho da imagem, girar, espelhar, estrutura válida |
| `src/editor/edit_transform.c` | ramo do objeto inteligente na transformação por diálogo e por cantos (e na prévia) |
| `src/editor/edit_smart.*`, `editor_files.c` | converter, substituir (do arquivo) e exportar; recusas e histórico |
| `src/io/px_opx.c`, `src/io/px_psd.c` | versão 9; relatório do PSD |
| `src/bridge/bridge_document.c`, `bridge_state.c` | ABI e estado |
| `ui/features/smart_objects.py` | menus, diálogos de arquivo e gravação nas ações |

## Verificação

- `tests/test_smart.c` (111 verificações): núcleo (geração no lugar é cópia exata, validação de
  cantos), converter e recusas, reduzir e voltar sem perda contra a camada comum, escala +
  rotação com lados e ângulo conferidos, perspectiva com máscara, quadrilátero cruzado e
  bloqueio sem mudança, prévia sem mudar o documento (e com a máscara na identidade), tamanho da imagem 50 % e de volta
  idêntico, giro e espelho iguais à geração, cortar sem perder conteúdo, rasterizar, duplicar
  compartilhando, substituir centrado, `.opx` v9 ida e volta exata (cantos em `f64`) e arquivo
  truncado recusado.
- `tests/test_qt_ui.py::test_smart_object_convert_transform_replace_export`: menu, selo,
  ações habilitadas, um quarto e volta pelos cantos com a região idêntica, substituir
  (mesmo centro e escala), exportar, gravação na ação, rasterizar e desfazer.
- `tests/test_cli.py::test_smart_object_commands`: os três comandos, borda nítida de volta
  depois de 25 % e 400 %, recusa de preenchimento e de extensão.
- Capturas com objeto girado no painel e o submenu, nos temas grafite e branco, em 1100 × 700 e
  800 × 500.

## Limitações

- O conteúdo é uma imagem achatada: não há documento aninhado para abrir e editar camadas
  internas (“Editar conteúdo”), nem objeto vinculado a arquivo externo.
- Sem filtros inteligentes: ajustes e filtros pedem rasterizar.
- As alças da transformação ficam no retângulo da camada (como numa camada comum), não nos
  cantos do conteúdo girado; o resultado é o mesmo, mas o quadro não acompanha a rotação.
- Deformar (malha) e marionete não existem para nenhuma camada.
- Colocar imagem cria camada comum; para objeto inteligente, converta depois (sem perda, a
  camada entra em 100 %).
