---
description: >-
  Baixe o OpenPix Studio para Windows, macOS ou Linux: o assistente de instalação, a imagem de disco, o pacote nativo e como compilar a partir das fontes.
---

# Instalar

O OpenPix Studio roda no **Windows**, no **Linux** e no **macOS**. A lógica de preparar, compilar,
executar e empacotar é a mesma nos três (`tools/openpixstudio.py`); cada sistema só tem o envoltório
que acha o Python e repassa os argumentos.

## Baixar

A versão mais recente está no GitHub. Escolha o pacote do seu sistema:

<div class="op-install-downloads">
  <a class="op-install-download" data-release-download="windows" href="https://github.com/AlefRP/openpixstudio/releases/latest">
    <span class="op-install-download__badge">Recomendado para você</span>
    <span class="op-install-download__os">Windows</span>
    <span class="op-install-download__file">Instalador · .exe</span>
  </a>
  <a class="op-install-download" data-release-download="macos" href="https://github.com/AlefRP/openpixstudio/releases/latest">
    <span class="op-install-download__badge">Recomendado para você</span>
    <span class="op-install-download__os">macOS</span>
    <span class="op-install-download__file">Imagem de disco · .dmg</span>
  </a>
  <a class="op-install-download" data-release-download="linux" href="https://github.com/AlefRP/openpixstudio/releases/latest">
    <span class="op-install-download__badge">Recomendado para você</span>
    <span class="op-install-download__os">Linux</span>
    <span class="op-install-download__file">Pacote · .tar.gz</span>
  </a>
</div>

Os botões levam direto ao arquivo correspondente na última release. Enquanto não houver uma
release publicada, eles abrem a página de releases do GitHub. A [seção de
pacotes](#pacotes) abaixo explica o que há em cada arquivo.

## Pacotes

Cada sistema sai no formato dele, gerado das mesmas fontes.

!!! warning "O executável precisa ficar junto da pasta `_internal`"

    É nela que estão o Python e o Qt. Mova um sem o outro e o programa não abre.

| Sistema | O que você recebe | Arquivo |
| --- | --- | --- |
| Windows | Assistente de instalação | `OpenPixStudio-Setup-<versão>.exe` |
| Windows | `OpenPixStudio.exe` e `_internal`, portátil | `.zip` |
| macOS | O aplicativo numa imagem de disco | `.dmg` |
| Linux | Executável, `_internal` e um script de instalação | `.tar.gz` |

### Windows { #windows }

O assistente instala para todos os usuários (`C:\Program Files\OpenPix Studio`, com permissão de
administrador) ou só para você (`%LOCALAPPDATA%\Programs\OpenPix Studio`, sem administrador). Cria
atalhos, associa `.opx` e aparece em *Aplicativos instalados*. Aberto de novo, oferece
**Atualizar** ou **Desinstalar**. Também aceita `--silent`, `--target <pasta>` e `--all-users`.

### macOS { #macos }

`OpenPixStudio.app` dentro de um `.dmg` com atalho para `/Applications`. Não há assistente:
arrastar o aplicativo para a pasta Aplicativos é a instalação.

### Linux { #linux }

A mesma pasta com `openpixstudio.desktop`, ícone e `instalar.sh`, compactada em `.tar.gz`.
Também não há assistente: o `instalar.sh` copia tudo para `~/.local`.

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
