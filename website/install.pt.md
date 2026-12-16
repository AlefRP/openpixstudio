# Instalar

O OpenPix Studio roda no **Windows**, no **Linux** e no **macOS**. A lógica de preparar, compilar,
executar e empacotar é a mesma nos três (`tools/openpixstudio.py`); cada sistema só tem o envoltório
que acha o Python e repassa os argumentos.

## Pacotes

Cada sistema sai no formato dele:

| Sistema | O que você recebe |
| --- | --- |
| Windows | `OpenPixStudio.exe` mais a pasta `_internal` (com Python e Qt) e um `.zip`. Há também o assistente: `OpenPixStudio-Setup-<versão>.exe` |
| Linux | A mesma pasta com `openpixstudio.desktop`, ícone e `instalar.sh`, compactada em `.tar.gz` |
| macOS | `OpenPixStudio.app` dentro de um `.dmg` com atalho para `/Applications` |

O executável precisa permanecer junto da sua pasta `_internal`.

### O assistente do Windows

O assistente instala para todos os usuários (`C:\Program Files\OpenPix Studio`, com permissão de
administrador) ou só para você (`%LOCALAPPDATA%\Programs\OpenPix Studio`, sem administrador). Cria
atalhos, associa `.opx` e aparece em *Aplicativos instalados*. Aberto de novo, oferece
**Atualizar** ou **Desinstalar**. Também aceita `--silent`, `--target <pasta>` e `--all-users`.

No Linux e no macOS não há assistente: a instalação é o pacote nativo (`instalar.sh` copia
para `~/.local`; o `.app` vai para `/Applications`).

## A partir das fontes

São necessários **Python 3.10–3.15**, **CMake 3.20+**, **Ninja** e um compilador **C11**
(MinGW-w64 ou MSVC no Windows, GCC ou Clang no Linux, Clang do Xcode no macOS — com
`brew install libomp` para o OpenMP). As versões de Python e Qt estão fixadas em
`ui/requirements*.txt`; as bibliotecas C estão em `third_party`.

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1
    ```

    ```powershell
    .\open-pix-studio.cmd
    ```

=== "Linux e macOS"

    ```sh
    tools/openpixstudio.sh setup
    ```

    ```sh
    ./open-pix-studio.sh
    ```

`open-pix-studio.cmd` e `./open-pix-studio.sh` são o launcher de desenvolvimento: recompilam o motor e
executam as fontes, evitando abrir um pacote antigo depois de alterar o código. Cada script da
raiz tem o par dos dois lados — `open-pix-studio-cli.cmd` e `./open-pix-studio-cli.sh` para a linha de
comando, `build-installer.cmd` e `./build-package.sh` para gerar o que se instala. Os comandos
gerais passam pelo condutor: `tools/openpixstudio.ps1 <comando>` no Windows,
`tools/openpixstudio.sh <comando>` nos outros; `--help` lista todos.

### Gerar os pacotes

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1
    ```

=== "Linux e macOS"

    ```sh
    ./build-package.sh
    ```

O assistente do Windows sai de `.\build-installer.cmd`, que grava
`dist\OpenPixStudio-Setup-<versão>.exe`.

!!! note "Onde ficam os arquivos gerados"

    Builds, ambiente Python, pacotes, ícones rasterizados e capturas são criados em
    `%LOCALAPPDATA%/OpenPixStudio/workspaces/<identificador-do-projeto>` no Windows,
    `~/Library/Caches/OpenPixStudio/...` no macOS e `$XDG_CACHE_HOME/OpenPixStudio/...` no Linux,
    sempre **fora da árvore fonte**. A exceção é o instalador final, em `dist/`.
    `OPENPIXSTUDIO_WORK_DIR` escolhe outra área externa.
