# Windows, Linux e macOS

O Alpha Pix é um programa de mesa para os três sistemas. O motor C11 é portátil desde
sempre (só `src/io/px_file.c` e `src/bridge/bridge_gpu.c` têm ramos por sistema); o que
mudava de um para o outro era a casca: scripts, janela e pacote. Este documento reúne o
que cada sistema faz, por que, e **o que foi verificado onde**.

## Um condutor, envoltórios finos

Toda a lógica de preparar, compilar, executar, verificar e empacotar está em
[`tools/alphapix.py`](../tools/alphapix.py), que roda no Python do sistema e não depende
de nada (é ele quem cria o ambiente virtual). Os scripts de cada sistema só acham o
Python e repassam os argumentos:

| Sistema | Entrada | Envoltórios |
| --- | --- | --- |
| Windows | `alpha-pix.cmd`, `alpha-pix-cli.cmd`, `build-installer.cmd` | `tools/alphapix.ps1` e os `tools/*-ui.ps1` |
| Linux e macOS | `./alpha-pix.sh`, `./alpha-pix-cli.sh`, `./build-package.sh` | `tools/alphapix.sh` |

Na raiz, cada tarefa tem o mesmo par dos dois lados — abrir, linha de comando e gerar o
pacote —, e todos chamam o condutor. Os comandos gerais (`setup`, `check`, `bench`, `paths`)
entram por `tools/alphapix.ps1 <comando>` ou `tools/alphapix.sh <comando>`, sem script
próprio na raiz. O par de `build-installer.cmd` é `build-package.sh`: no Windows sai um
assistente de instalação, nos outros o pacote nativo, que é como se instala software por lá.

`tests/test_tooling.py` recusa um envoltório que traga lógica de verdade (`cmake`,
`ctest`, `pip install`, PyInstaller) e confere que o condutor e `ui/paths.py` resolvem a
**mesma** área externa — um build num lugar e a biblioteca procurada noutro seria uma
falha silenciosa.

### Comandos

| O que | Windows | Linux e macOS |
| --- | --- | --- |
| Preparar | `powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1` | `tools/alphapix.sh setup` |
| Executar | `.\alpha-pix.cmd` | `./alpha-pix.sh` |
| Linha de comando | `alpha-pix-cli.cmd --help` | `./alpha-pix-cli.sh --help` |
| Verificar tudo | `powershell -ExecutionPolicy Bypass -File tools/check.ps1` | `tools/alphapix.sh check` |
| Empacotar | `powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1` | `./build-package.sh` |
| Medir | `powershell -ExecutionPolicy Bypass -File tools/bench.ps1` | `tools/alphapix.sh bench` |
| Instalador | `.\build-installer.cmd` | — (o pacote nativo é a instalação) |
| Caminhos gerados | `. .\tools\workspace-paths.ps1` | `. tools/workspace-paths.sh` |

`python tools/alphapix.py --help` lista tudo; os dois lados chamam o mesmo programa.

## Área externa

Builds, ambiente Python, pacotes, ícones e capturas ficam **fora da árvore fonte**, numa
pasta por projeto (`ui/paths.py` e o condutor calculam a mesma chave):

| Sistema | Base |
| --- | --- |
| Windows | `%LOCALAPPDATA%/AlphaPix/workspaces/<chave>` |
| macOS | `~/Library/Caches/AlphaPix/workspaces/<chave>` |
| Linux | `$XDG_CACHE_HOME`(ou `~/.cache`)`/AlphaPix/workspaces/<chave>` |

`ALPHAPIX_WORK_DIR` troca a pasta. Registros de falha e o arquivo de controle da
automação seguem a convenção de cada sistema (`ui/paths.py`).

## Compilar o motor

Ninja em todos os sistemas: é um gerador de uma configuração só, e a biblioteca sai em
`build/src/bridge/alphapix_native.{dll,so,dylib}`, que é onde `ui/paths.py` procura. Sem
Ninja o condutor cai no gerador padrão no Linux e no macOS (Make, também de uma
configuração); no Windows ele para e pede o Ninja, porque o gerador do Visual Studio
mudaria esse caminho.

- **OpenMP.** MinGW liga `libgomp` pelo nome; GCC e Clang no Linux usam o `FindOpenMP`.
  O AppleClang não traz OpenMP: o CMake procura a `libomp` do Homebrew
  (`brew install libomp`) e, sem ela, o motor roda numa thread só — correto, mais lento.
- **macOS.** `CMAKE_OSX_DEPLOYMENT_TARGET` começa em 11.0, o mesmo piso do `Info.plist`.
- **GPU.** `src/bridge/bridge_gpu.c` carrega OpenCL em tempo de execução e hoje só tem o
  ramo do Windows; nos outros sistemas o gancho devolve `false` e o CPU faz tudo
  (resultado idêntico, sem aceleração). Ver "O que falta".

## A janela

| Sistema | Moldura | Menus | Botões da janela |
| --- | --- | --- | --- |
| Windows | sem moldura; a barra integrada ocupa o lugar dela | na barra integrada | desenhados por nós (`CaptionButton`) |
| Linux | sem moldura; mesma barra | na barra integrada | desenhados por nós |
| macOS | **moldura nativa** | barra global do sistema | semáforos do sistema |

A decisão do macOS é de propósito. Lá os controles ficam à esquerda, desenhados pelo
sistema, e os menus pertencem à barra global — uma barra integrada teria de ceder o
espaço dos semáforos e ainda assim deixaria a barra de menus vazia. `ui/window.py`
(`_install_title_bar`) escolhe por `sys.platform`: fora do macOS a janela recebe
`FramelessWindowHint`, a `TitleBar` e o `FramelessResizer`; no macOS nada disso é criado
e o `QMenuBar` vai para `setMenuBar`, onde o Qt o entrega à barra do sistema.

Mover e redimensionar usam `QWindow.startSystemMove`/`startSystemResize`, então encaixe,
animação e o comportamento do compositor são os do sistema — no Linux isso vale tanto em
X11 quanto em Wayland. O acabamento por API do Windows (cantos arredondados, cor da borda
e da barra de título dos diálogos, em `ui/components/title_bar.py`) devolve `False` fora
do Windows e some sem efeito colateral.

A fonte base também muda: Segoe UI 9 no Windows, a fonte do sistema em 13 no macOS, e no
Linux a que o fontconfig escolher — fixar uma família lá atropelaria o tema do usuário.

## Pacotes

`package` gera, na área externa, o pacote nativo do sistema em que roda:

| Sistema | Saída |
| --- | --- |
| Windows | `desktop/AlphaPix/` (`AlphaPix.exe` + `alphapix-cli.exe` + `_internal`) e `artifacts/AlphaPix-<versão>-windows-<arq>.zip` |
| Linux | `desktop/AlphaPix/` com `alphapix.desktop`, ícone e `instalar.sh`, e `artifacts/AlphaPix-<versão>-linux-<arq>.tar.gz` |
| macOS | `desktop/AlphaPix.app` e `artifacts/AlphaPix-<versão>-macos-<arq>.dmg` (com atalho para `/Applications`) |

O `.app` leva `Info.plist` com nome exibido, versão, Retina e os tipos de arquivo que ele
abre (`.apx`/`.phx` como dono, imagens como alternativa). O `instalar.sh` do Linux copia
para `~/.local` e registra o atalho — nada de root, nada fora da pasta do usuário.

O **assistente de instalação continua só no Windows**: `ui/installer/` mexe no registro,
no menu Iniciar e na associação de `.apx`, que não têm equivalente nos outros sistemas.
Linux e macOS usam o pacote nativo deles, que é como se instala software por lá.

`tools/gen_app_icon.py` rasteriza a marca vetorial em `.ico` (Windows), `.icns` (macOS,
escrito aqui mesmo, sem precisar das ferramentas da Apple) e PNG (Linux e prévias).

## Integração contínua

[`.github/workflows/ci.yml`](../.github/workflows/ci.yml) roda `check` e `package` numa
matriz `windows-latest` / `ubuntu-latest` / `macos-latest` e publica os três pacotes como
artefatos.

## O que foi verificado, e onde

Honestidade antes de promessa: a máquina de desenvolvimento é Windows.

| | Windows | Linux | macOS |
| --- | --- | --- | --- |
| Build do motor (avisos como erro) | sim, MinGW | sim, GCC 13.3 (Ubuntu 24.04) | não verificado |
| 26 testes nativos (Release e Debug) | sim | sim | não verificado |
| 206 testes Qt e da fronteira Python/C | sim | sim | não verificado |
| Pacote | sim | sim (`.tar.gz`, 65 MB) | não verificado |
| Programa empacotado abrindo e editando | sim | sim (janela e `alphapix-cli` editando e exportando) | não verificado |

O Linux foi verificado numa Ubuntu 24.04 (WSL 2), com a janela aberta pelo plugin `xcb`.
**Nada do macOS foi executado**: o que existe é o caminho de build, de janela e de pacote
escrito para ele e a matriz de CI que o cobre. Enquanto o repositório não tiver um
remoto no GitHub, o CI não roda, e a coluna do macOS continua sem evidência.

## O que falta

- Rodar o CI de verdade (precisa de um remoto) e conferir a coluna do macOS.
- Wayland puro: a verificação foi em X11 (`xcb`). O caminho é o mesmo, o compositor não.
- OpenCL no Linux e no macOS: `bridge_gpu.c` só tem o ramo do Windows
  (`LoadLibraryA`/`GetProcAddress`/`SRWLOCK`); o equivalente POSIX é `dlopen`/`dlsym` e um
  mutex, com a mesma estrutura.
- Assinatura e notarização do `.app`, e AppImage ou pacote `.deb`/`.rpm` se o Alpha Pix
  for distribuído pelas lojas de cada sistema.
