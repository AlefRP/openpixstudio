<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/banner-dark.svg">
  <img src="assets/readme/banner-light.svg" alt="Alpha Pix — editor de imagens com motor C11 e interface Qt 6" width="100%">
</picture>

**[Recursos](#recursos)** · **[Instalar](#instalar-e-executar)** · **[Arquitetura](#arquitetura-modular)** · **[Testes](#compilar-e-testar)** · **[Contratos](specs/README.md)** · **[Documentação](docs/architecture.md)**

</div>

Alpha Pix é um editor de imagens de mesa: o processamento de pixels vive num **motor C11**
e a interface é **Qt 6 (PySide6)**. O espaço de trabalho reúne ferramentas, opções
contextuais, documentos em abas, cores, camadas e histórico, nos temas **grafite** e
**branco** — o mesmo esquema de cores, invertido.

No código o nome é `alphapix` (biblioteca `alphapix_native`, alvos CMake, variáveis
`ALPHAPIX_*`) e os projetos usam a extensão `.apx`; projetos `.phx` antigos ainda abrem e
são salvos como `.apx`. A marca é o alfa vermelho com rastro de pixels sobre fundo
transparente (`assets/brand.svg`, com variante simplificada para 16–32 px).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/app-dark.png">
  <img src="assets/readme/app-light.png" alt="Janela do Alpha Pix: barra de título integrada, caixa de ferramentas, tela com xadrez de transparência e painel Estúdio" width="100%">
</picture>

## Recursos

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/features-dark.svg">
  <img src="assets/readme/features-light.svg" alt="Camadas e grupos, seleções, pintura, 81 ajustes e filtros, transformar, texto reeditável, objetos inteligentes, histórico e ações, linha de comando" width="100%">
</picture>

<details>
<summary><b>Lista completa do que já funciona</b></summary>

<br>

- **Camadas raster** — opacidade, 27 modos de mesclagem, visibilidade, bloqueio,
  duplicação, ordenação, fusão e deslocamento.
- **Grupos e camadas de ajuste** — agrupar, desagrupar e mover camadas entre grupos;
  ajustes não destrutivos com máscara, reeditáveis, avaliados na composição.
- **Seleções** — retângulo, elipse, laço, varinha mágica e operações de combinação;
  **Seleção → Modificar** com difusão, expandir, contrair e borda.
- **Pintura** — pincel, lápis, borracha, balde, degradê e conta-gotas.
- **Carimbo (`S`)** — `Alt+clique` define a origem; pintar copia a camada ativa, com
  alinhamento, seleção, opacidade e um estado de histórico por traço.
- **Transformar camada (`Ctrl+T`)** — escala, proporções vinculadas, rotação arbitrária e
  deslocamento, além de inclinar, distorcer e perspectiva. Preserva transparência e pixels
  fora da tela; confirmar registra uma edição reversível.
- **Texto (`T`) reeditável** — fonte instalada, tamanho, negrito/itálico, cor e alinhamento.
  A camada guarda o texto e pode ser reaberta; para pintar sobre ela, Camada → Rasterizar.
- **Objetos inteligentes** — converter, transformar sem perda, substituir o conteúdo e
  exportar a origem.
- **Máscaras** — máscara de camada (revelar tudo, ocultar tudo ou a partir da seleção;
  inverter, preencher, ativar/desativar, carregar como seleção, aplicar e excluir),
  máscara de recorte, máscara rápida e pintura na máscara.
- **81 ajustes e filtros** (24 ajustes e 57 filtros) com prévia ao vivo — curvas, níveis por
  canal, exposição, vibratilidade, equilíbrio de cores, preto e branco, filtro de fotos,
  temperatura, mapa de degradê, tons/contraste automáticos, desfoque de movimento, mediana,
  passa-alta, brilho difuso, pintura a óleo, vinheta, redemoinho, pinçar, ondas, nuvens,
  mínimo/máximo e os filtros da leva 4 (desfoques, ruído, pixelização, distorção,
  renderização, estilização e vídeo). Lista completa nas fichas
  [06](specs/06-ajustes-e-filtros.md), [15](specs/15-mascara-texto-e-efeitos.md) e
  [22](specs/22-ajustes-e-filtros-leva-4.md).
- **Camadas de preenchimento** (cor sólida, degradê), **guias** com encaixe em guias, grade e
  bordas, **canais alfa** (salvar/carregar seleção) e transformar seleção
  ([ficha 17](specs/17-camadas-e-documento.md)).
- **Imagem** — tamanho da imagem e da tela, corte, rotação, espelhamento e mesclar visíveis.
- **Arquivos** — projetos `.apx` gravados de forma atômica (uma falha ao salvar não destrói o
  arquivo anterior; a versão 2 guarda máscaras e texto, a 3 grupos e ajustes, a 4 recorte,
  preenchimento, guias e canais, a 5 bibliotecas e degradês, a 6 ajustes com mais de oito
  parâmetros, a 7 estilos de camada, a 8 caminhos de forma e a 9 objetos inteligentes).
  Importa PNG, JPEG, BMP, TGA, GIF, HDR, TIFF, PCX, WBMP, PNM/PAM/PFM, Pixar, Cineon/DPX e
  PSD/PSB; exporta PNG, JPEG, BMP, TGA, TIFF, PSD em camadas, PCX, WBMP, PNM/PAM/PFM, HDR,
  Pixar, Cineon e DPX.
- **Espaço de trabalho** — histórico, vários documentos, zoom, arrastar arquivos, painéis
  ajustáveis ou flutuantes, barra de título integrada e amostras em faixas agrupadas com
  "Minhas cores"; tema e disposição ficam salvos entre sessões.
- **Ações e lote** — gravar uma sequência de operações e repeti-la sobre vários arquivos.
- **Linha de comando** — `alpha-pix-cli.cmd --help` / `./alpha-pix-cli.sh --help` (ou `python -m ui.cli`) edita e exporta sem
  abrir janela; com `--bridge` dirige a janela já aberta. Contrato em
  [specs/20](specs/20-automacao-e-linha-de-comando.md).

</details>

Ainda não inclui texto de parágrafo, formas personalizadas e operações booleanas de vetor,
ajustes e texto editáveis vindos do PSD, nem 16 bits por canal na edição. O carimbo amostra
somente a camada ativa. Grupos e ajustes usam composição por região com halo; efeitos não
locais ainda recompoem a camada inteira a cada passo. Veja o [roadmap](specs/10-roadmap.md).

## Instalar e executar

Windows, Linux e macOS. A lógica de preparar, compilar, executar e empacotar é a mesma nos
três (`tools/alphapix.py`); cada sistema só tem o envoltório que chama o Python.

**Windows**

```powershell
powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1
```

```powershell
.\alpha-pix.cmd
```

**Linux e macOS**

```sh
tools/alphapix.sh setup
```

```sh
./alpha-pix.sh
```

`alpha-pix.cmd` e `./alpha-pix.sh` são o launcher de desenvolvimento: recompilam o motor e
executam as fontes com o ambiente externo, evitando abrir um pacote antigo após alterações
de código. Cada script da raiz tem o par dos dois lados — `alpha-pix-cli.cmd` e `./alpha-pix-cli.sh`
para a linha de comando, `build-installer.cmd` e `./build-package.sh` para gerar o que se
instala. Os comandos gerais passam pelo condutor: `tools/alphapix.ps1 <comando>` no Windows,
`tools/alphapix.sh <comando>` nos outros; `--help` lista todos.

Para compilar a partir das fontes: **Python 3.10–3.15**, **CMake 3.20+**, **Ninja** e um
compilador **C11** (MinGW-w64 ou MSVC no Windows, GCC ou Clang no Linux, Clang do Xcode no
macOS — com `brew install libomp` para o OpenMP). As versões Python/Qt estão fixadas em
`ui/requirements*.txt`; as bibliotecas C estão em `third_party`. O que muda de um sistema
para o outro — janela, pacote e o que foi verificado onde — está em
[docs/plataformas.md](docs/plataformas.md).

### Gerar o instalador (Windows)

```powershell
.\build-installer.cmd
```

Prepara o ambiente, compila o motor, empacota o aplicativo e grava
`dist\AlphaPix-Setup-<versão>.exe` (a pasta `dist/` é ignorada pelo git; build e pacote
intermediário ficam na área externa). `-OutputDir <pasta>` escolhe outro destino.

O instalador instala para todos os usuários (`C:\Program Files\Alpha Pix`, com permissão de
administrador) ou só para você (`%LOCALAPPDATA%\Programs\Alpha Pix`, sem administrador), cria
atalhos, associa `.apx` e aparece em "Aplicativos instalados". Aberto de novo, oferece
**Atualizar** ou **Desinstalar**. Também aceita `--silent`, `--target <pasta>` e
`--all-users`; detalhes em [docs/architecture.md](docs/architecture.md#instalador).

### Pacote do sistema

```powershell
powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1
```

```sh
./build-package.sh
```

Cada sistema sai no formato dele: no **Windows**, `AlphaPix.exe` + `_internal` (com Python e
Qt) e um `.zip`; no **Linux**, a mesma pasta com `alphapix.desktop`, ícone e `instalar.sh`,
compactada em `.tar.gz`; no **macOS**, `AlphaPix.app` dentro de um `.dmg` com atalho para
`/Applications`. O executável precisa permanecer junto da sua pasta `_internal`.

O assistente de instalação acima é só do Windows — no Linux e no macOS a instalação é o
pacote nativo (`instalar.sh` copia para `~/.local`; o `.app` vai para `/Applications`).

> [!NOTE]
> Builds, ambiente Python, pacotes, ícones rasterizados e capturas são criados em
> `%LOCALAPPDATA%/AlphaPix/workspaces/<identificador-do-projeto>` no Windows,
> `~/Library/Caches/AlphaPix/...` no macOS e `$XDG_CACHE_HOME/AlphaPix/...` no Linux, sempre
> **fora da árvore fonte** — a exceção é o instalador final, em `dist/`. `ALPHAPIX_WORK_DIR` escolhe outra área externa.
> `knowledge-base/` é preservada como consulta, excluída do código, dos testes e da distribuição.

## Arquitetura modular

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/arch-dark.svg">
  <img src="assets/readme/arch-light.svg" alt="core ← io ← editor ← bridge no C; paths e themes ← brand, style, native e translations ← components ← dialogs ← features ← window ← main e installer no Python" width="100%">
</picture>

É um monólito modular: cada módulo só depende dos que estão abaixo dele, e
`tools/check_architecture.py` falha se um include ou import subir de camada.

Processamento de pixels, composição, pintura, transformações e histórico ficam no **C**. Qt
fornece widgets, tela e renderização nativa de fontes. A interface usa `ui/components` para
apresentação e sinais, `ui/window.py` para coordenação e `ui/features` para os fluxos de mesa;
`ui/themes.py` guarda cores e medidas do design, e `ui/style.py` as aplica. A ponte
`src/bridge` expõe o editor nativo sem exportar suas estruturas internas.

Só `ui/native.py` carrega a biblioteca e conhece a ABI `qx_*`. A ponte confere toda entrada
(índices, números não finitos, caminhos) e sempre devolve JSON válido. Qt é o único frontend:
o antigo frontend C e suas dependências exclusivas foram retirados.

[Arquitetura detalhada](docs/architecture.md) · [Instruções para agentes](AGENTS.md) ·
[Contratos funcionais](specs/README.md)

## Compilar e testar

Um comando verifica tudo, igual nos três sistemas:

```powershell
powershell -ExecutionPolicy Bypass -File tools/check.ps1
```

```sh
tools/alphapix.sh check
```

Ele cobre fronteiras entre módulos, build com avisos como erro, testes nativos em Release e
em Debug (invariantes do histórico) e os testes da interface. Para rodar as partes
separadamente (o helper centraliza caminhos; não é preciso criar `build` ou `.venv` no
projeto):

```powershell
. .\tools\workspace-paths.ps1
```

```sh
. tools/workspace-paths.sh   # define ALPHAPIX_BUILD_DIR, ALPHAPIX_PYTHON e companhia
```

```powershell
cmake --build $AlphaPixBuildDir
```

```powershell
ctest --test-dir $AlphaPixBuildDir --output-on-failure
```

```powershell
& $AlphaPixPython -B -m unittest discover -s tests -p "test_*.py"
```

Os testes nativos cobrem o domínio e as operações do editor, incluindo carimbo, transformação
e inserção RGBA. Os testes Qt exercitam fluxos de edição pela fronteira nativa. Uma alteração
deve verificar os casos afetados de pixels, transparência, seleção, bloqueio, undo/redo e
falhas sem edição parcial.

Para uma captura da interface sem controlar a área de trabalho:

```powershell
. .\tools\workspace-paths.ps1; $env:QT_QPA_PLATFORM = 'offscreen'; & $AlphaPixPython -B -m ui --capture "$AlphaPixArtifactsDir/visual-review/dark.png" --size 1440x900
```

Use `--light` para o tema branco e `QT_SCALE_FACTOR` para outras escalas. As verificações
visuais devem incluir os dois temas, janelas pequenas, diálogos e DPI; um teste de geometria
não substitui a inspeção da imagem. Resultados de uma máquina não garantem todas as
resoluções nem o desempenho de um editor comercial.

## Fontes e dependências

```text
src/             motor C, I/O, operações do editor e ABI
ui/              pacote Qt: components/, dialogs/, features/ e coordenação
assets/          marca Alpha Pix, ícones vetoriais de origem e imagens do README
tests/           testes nativos e de integração Qt
tools/           preparação, build, execução, pacote e geração de assets
cmake/           funções de compilação
specs/           contratos funcionais e roadmap
docs/            arquitetura, pesquisa e avisos de dependências
docs/research/   notas de pesquisa, fora do controle de versão
```

A organização das ferramentas segue convenções correntes de editores de imagem e a
arquitetura pública do
[PhotoCraft](https://github.com/storytold/photocraft/blob/main/docs/architecture.md). Os temas
partem da hierarquia tonal do
[VS Code](https://code.visualstudio.com/api/references/theme-color) como referência, com
desenho e implementação próprios; os ícones são [Lucide](https://lucide.dev) (ISC) com
ícones próprios na mesma grade. As notas de pesquisa ficam em `docs/research/`, fora do
controle de versão, e registram as fontes funcionais e o alcance da evidência estática.

[Dependências C e ícones](third_party/README.md) ·
[Avisos Qt/Python](docs/qt-notices/README.md)
