# Trabalhar no OpenPix Studio (código: openpixstudio)

OpenPix Studio usa Qt 6/PySide6 para a interface principal e C11 para o motor de edição,
no Windows, no Linux e no macOS. Leia [docs/architecture.md](docs/architecture.md) para as
fronteiras, [docs/platforms.md](docs/platforms.md) para o que muda em cada sistema e
[specs/README.md](specs/README.md) para contratos do domínio.

## Fronteiras do código

- `src/core`: algoritmos, pixels, documento e histórico; sem Qt, janela ou arquivos.
- `src/io`: formatos e caminhos UTF-8; não conhece widgets.
- `src/editor`: operações, sessões e ferramentas; valida a ação e registra o histórico.
- `src/bridge`: ABI C opaca e cache de composição. Não exportar layouts de structs do editor.
- `ui/native.py`: assinaturas e posse de buffers da fronteira Python/C.
- `ui/components`: apresentação Qt e sinais de intenção. `ui/window.py` coordena a aplicação.
- `ui/features`: fluxos de ferramentas desktop; algoritmos de imagem continuam no C.
- `ui/themes.py`: cores semânticas dos temas Tinta (escuro) e Papel (claro); `ui/style.py`
  aplica os tokens. A marca é um O de pixels violeta com os subpixels R/G/B no canto aberto.
- `ui/dialogs`: diálogos de documento e efeitos; `ui/components/canvas.py` apresenta o documento.
- Qt é o único frontend. Não reintroduzir o antigo app C ou dependências GLFW/Nuklear.
- Idiomas: `README.md`, `docs/` e `website/` em **inglês**; `specs/` e este arquivo em
  português. `website/` são as páginas do site (MkDocs Material): `x.md` é o inglês e a
  origem, `x.pt.md` e `x.es.md` as traduções — mude o inglês primeiro e leve a mudança
  para as outras duas. `website/css` e `website/js` são os arquivos estáticos (o botão
  de download escolhe o sistema em `js/download.js`), e `site-theme/` é o modelo que
  acrescenta Open Graph e dados estruturados à cabeça das páginas. O site é gerado por `tools/openpixstudio.py docs` e publicado no GitHub
  Pages por `.github/workflows/docs.yml` a cada push na `main`.
- Windows, Linux e macOS são sistemas de primeira classe. Código específico de um deles fica
  atrás de `sys.platform` (ou `#ifdef`) e tem o caminho dos outros dois escrito; a janela sem
  moldura é do Windows e do Linux, o macOS usa a moldura e a barra de menus nativas
  (`docs/platforms.md`).
- `ui` é um pacote: use imports `ui.*` e inicie com `python -m ui`.

Dependências só descem: `core <- io <- editor <- bridge` e, no Python,
`paths, themes <- brand, style, native, translations <- components <- dialogs <- features <- window <- main, installer`.
Um módulo novo em `ui/` declara seu nível em `tools/check_architecture.py`. Entradas
vindas de arquivo ou da ABI são conferidas na fronteira: índices, números não finitos,
tamanho de buffer e posição de camada (`PX_LAYER_OFFSET_LIMIT`).

Adicione módulos por responsabilidade concreta. Reutilize o motor de pincel e o
registro de ações existentes em vez de criar variantes paralelas. Operações que
mudam pixels devem declarar seleção, bloqueio, offsets e política de histórico.
Um gesto confirmado produz um estado; falhas validadas preservam o documento.

Pixels são RGBA8 com alfa não premultiplicado. Rasters/máscaras usam contagem de
referências e cópia na escrita. Contadores e estado do editor pertencem à thread
da UI; OpenMP pode processar regiões independentes, sem alterar a posse.

## Arquivos e execução

- Preserve `knowledge-base/` como consulta isolada. Não importar nem empacotar seu
  conteúdo; builds e testes devem funcionar sem essa pasta.
- Registre no mesmo dia, em `knowledge-base/CONSULTAS.md`, o que for lido em
  `knowledge-base/`. Uma sessão que abriu material bruto (descompilado, código recuperado,
  binário via REA) não altera `src/` nem `ui/` depois disso.
- Gere builds, ambiente Python, pacotes e capturas na área externa definida por
  `tools/openpixstudio.py` / `ui/paths.py` (`%LOCALAPPDATA%`, `~/Library/Caches` ou
  `$XDG_CACHE_HOME`). Evite novos artefatos na árvore fonte.
- `assets/brand.svg` (e `brand-small.svg`, até 32 px) é a fonte da marca; PNG, ICO e ICNS são produtos do gerador. Nome exibido: `ui/brand.py` e `PX_APP_NAME` em `src/core/px_base.h`.
- Toda a lógica de preparar, compilar, executar, verificar e empacotar está em
  `tools/openpixstudio.py`, o mesmo nos três sistemas; `tools/*.ps1`, `tools/*.sh` e os scripts da
  raiz (`open-pix-studio.cmd`, `./open-pix-studio.sh` e companhia) só acham o Python e repassam
  argumentos. Não repita lógica num envoltório (`tests/test_tooling.py` recusa). Decisões por
  sistema em `docs/platforms.md`.

  | O que | Windows | Linux e macOS |
  | --- | --- | --- |
  | Preparar | `powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1` | `tools/openpixstudio.sh setup` |
  | Executar | `open-pix-studio.cmd` | `./open-pix-studio.sh` |
  | Linha de comando | `open-pix-studio-cli.cmd` | `./open-pix-studio-cli.sh` |
  | Verificar tudo | `powershell -ExecutionPolicy Bypass -File tools/check.ps1` | `tools/openpixstudio.sh check` |
  | Empacotar | `powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1` | `./build-package.sh` |
  | Caminhos gerados | `. .\tools\workspace-paths.ps1` | `. tools/workspace-paths.sh` |
  | Site da doc | `tools/openpixstudio.ps1 docs` | `tools/openpixstudio.sh docs` |

  Os scripts da raiz são pares: cada `.cmd` tem o `.sh` da mesma tarefa. Os comandos gerais
  passam pelo condutor (`tools/openpixstudio.ps1 <comando>` ou `tools/openpixstudio.sh <comando>`).

  `check` cobre fronteiras, build com avisos como erro, testes nativos (Release e Debug) e Qt.
- Linha de comando (sem janela, para scripts e agentes de IA): `open-pix-studio-cli.cmd --help`,
  `./open-pix-studio-cli.sh --help` ou `python -m ui.cli`; no pacote, `openpixstudio-cli`. Com `--bridge`
  (`run`, `serve`, `mcp`) edita a janela aberta, se o controle estiver ligado (Preferências ›
  Automação ou `OpenPixStudio --control`). Contrato em `specs/20-automacao-e-linha-de-comando.md`.
- `package` gera o pacote nativo do sistema em que roda: pasta e `.zip` no Windows, `.tar.gz`
  com atalho `.desktop` no Linux, `.app` e `.dmg` no macOS. O assistente de instalação é só do
  Windows: `build-installer.cmd` (chama `tools/package-installer.ps1`; código em `ui/installer`,
  e o par `build-package.sh` dos outros sistemas gera o pacote nativo, não um assistente;
  programa à parte no nível de `main`). Única saída dentro da árvore:
  `dist/OpenPixStudio-Setup-<versão>.exe`, ignorada pelo git; build e pacote intermediário ficam na
  área externa. Não generalize o assistente para os outros sistemas.
- Para testar por partes, carregue os caminhos (linha da tabela) e execute
  `ctest --test-dir $OpenPixStudioBuildDir --output-on-failure` e
  `& $OpenPixStudioPython -B tests/test_qt_ui.py` (no Linux e no macOS,
  `ctest --test-dir "$OPENPIXSTUDIO_BUILD_DIR" --output-on-failure` e `"$OPENPIXSTUDIO_PYTHON" -B tests/test_qt_ui.py`).

Para alterações no núcleo, verifique pixels/alpha, falhas, seleção/bloqueio e
undo/redo relevantes à operação. Para Qt, teste o fluxo real e confira capturas
nos dois temas e tamanhos afetados. Layout e DPI devem preservar controles e
atalhos; validar uma resolução não demonstra suporte a todas as combinações.

## Trabalho com agentes

Quando houver trabalho paralelo autorizado, divida por arquivos e contratos:

| Papel | Escopo típico |
| --- | --- |
| Núcleo | algoritmo C, operação do editor e testes nativos |
| Interface/design | componentes Qt, fluxos, tokens e verificação visual |
| Integração/build | ABI, paths, launcher, empacotamento e teste do conjunto |
| Pesquisa/revisão | evidência de comportamento, limites e revisão independente |

Combine a assinatura da ABI antes de integrar e anuncie a liberação de arquivos
compartilhados, especialmente CMakeLists e `bridge.c`. O coordenador revisa o
resultado integrado; um relatório de outro agente não substitui a execução dos
testes que dependem da integração.

Skills locais: `openpixstudio-native-feature` e `openpixstudio-ui-design` (em `.claude/skills/`
para o Claude Code); agentes `openpixstudio-core`, `openpixstudio-ui` e `openpixstudio-reviewer` em
`.claude/agents/`. Elas complementam
estes contratos e não ampliam o escopo solicitado. REA serve para evidência de
artefatos/runtime; fonte completa do repositório usa inspeção normal. Separe fatos
observados, documentação pública e decisões próprias; registre limitações.

## Integração modular

Use também `.claude/skills/openpixstudio-integration/SKILL.md` e o agente
`openpixstudio-integration` quando a mudança atravessar ABI, formato de projeto ou pacote.
Execute `python -B tools/check_architecture.py` para verificar imports/includes.
Os testes Qt podem ser reunidos com
`& $OpenPixStudioPython -B -m unittest discover -s tests -p "test_*.py"`.
Grupos e ajustes exigem testes de hierarquia, bloqueio herdado e composição;
transformações visuais precisam preservar a origem até a confirmação.
