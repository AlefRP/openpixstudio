# OpenPix Studio

O OpenPix Studio é um editor de imagens de mesa. O processamento de pixels vive num **motor C11**
e a interface é **Qt 6 (PySide6)**. O espaço de trabalho reúne ferramentas, opções
contextuais, documentos em abas, cores, camadas e histórico, nos temas **grafite** e
**branco** — o mesmo esquema de cores, invertido.

![Janela do OpenPix Studio: barra de título integrada, caixa de ferramentas, tela com xadrez de
transparência e painel Estúdio](img/app-dark.png#only-dark)
![Janela do OpenPix Studio: barra de título integrada, caixa de ferramentas, tela com xadrez de
transparência e painel Estúdio](img/app-light.png#only-light)

No código o nome é `openpixstudio` (biblioteca `openpixstudio_native`, alvos CMake, variáveis
`OPENPIXSTUDIO_*`) e os projetos usam a extensão `.opx`. Projetos `.phx` antigos ainda abrem e são
salvos como `.opx`.

## O que ele faz

- **Camadas raster** — opacidade, 27 modos de mesclagem, visibilidade, bloqueio, duplicação,
  ordenação, fusão e deslocamento.
- **Grupos e camadas de ajuste** — agrupar, desagrupar e mover camadas entre grupos; ajustes
  não destrutivos com máscara, reeditáveis, avaliados na composição.
- **Seleções** — retângulo, elipse, laço, varinha mágica e as operações de combinação, além de
  **Seleção → Modificar** com difusão, expandir, contrair e borda.
- **Pintura** — pincel, lápis, borracha, balde, degradê e conta-gotas.
- **Carimbo** — `Alt`+clique define a origem; pintar copia da camada ativa, com alinhamento,
  seleção, opacidade e um estado de histórico por traço.
- **Transformar** (`Ctrl+T`) — escala, proporções vinculadas, rotação arbitrária e
  deslocamento, além de inclinar, distorcer e perspectiva. Preserva transparência e pixels
  fora da tela; confirmar registra uma edição reversível.
- **Texto reeditável** (`T`) — fonte instalada, tamanho, negrito/itálico, cor e alinhamento. A
  camada guarda o texto e pode ser reaberta.
- **Objetos inteligentes** — converter, transformar sem perda acumulada, substituir o conteúdo
  e exportar a origem.
- **Máscaras** — máscara de camada (revelar tudo, ocultar tudo ou a partir da seleção;
  inverter, preencher, ativar/desativar, carregar como seleção, aplicar e excluir), máscara de
  recorte, máscara rápida e pintura na máscara.
- **81 ajustes e filtros** (24 ajustes e 57 filtros) com prévia ao vivo.
- **Camadas de preenchimento**, **guias** com encaixe, **canais alfa** e transformar seleção.
- **Arquivos** — projetos `.opx` gravados de forma atômica; importa e exporta uma lista longa
  de [formatos](formats.md).
- **Ações e lote** — gravar uma sequência de operações e repeti-la sobre vários arquivos.
- **Linha de comando** — editar e exportar sem abrir janela, ou dirigir a janela aberta
  ([linha de comando](cli.md)).

## Ainda não inclui

Texto de parágrafo, formas personalizadas e operações booleanas de vetor, ajustes e texto
editáveis vindos do PSD, nem 16 bits por canal na edição. O carimbo amostra somente a camada
ativa. Grupos e ajustes usam composição por região com halo; efeitos não locais ainda
recompõem a camada inteira a cada passo.

## Por onde começar

- [Instalar](install.md) — pacotes, assistente de instalação e compilar a partir das fontes.
- [Guia de uso](user-guide.md) — o espaço de trabalho, as ferramentas e os painéis.
- [Linha de comando](cli.md) — automação, lotes e agentes de IA.
- [Contribuir](contributing.md) — organização do repositório, fronteiras e testes.
