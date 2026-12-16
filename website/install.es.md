# Instalación

Alpha Pix funciona en **Windows**, **Linux** y **macOS**. La lógica para preparar, compilar,
ejecutar y empaquetar es la misma en los tres (`tools/alphapix.py`); cada sistema solo tiene el
envoltorio que localiza Python y pasa los argumentos.

## Paquetes

Cada sistema sale en su propio formato:

| Sistema | Qué recibe |
| --- | --- |
| Windows | `AlphaPix.exe` más la carpeta `_internal` (con Python y Qt) y un `.zip`. También hay un asistente: `AlphaPix-Setup-<versión>.exe` |
| Linux | La misma carpeta con `alphapix.desktop`, icono e `instalar.sh`, comprimida en `.tar.gz` |
| macOS | `AlphaPix.app` dentro de un `.dmg` con un acceso directo a `/Applications` |

El ejecutable debe permanecer junto a su carpeta `_internal`.

### El asistente de Windows

El asistente instala para todos los usuarios (`C:\Program Files\Alpha Pix`, con permiso de
administrador) o solo para usted (`%LOCALAPPDATA%\Programs\Alpha Pix`, sin administrador).
Crea accesos directos, asocia `.apx` y aparece en *Aplicaciones instaladas*. Al abrirlo de
nuevo, ofrece **Actualizar** o **Desinstalar**. También acepta `--silent`,
`--target <carpeta>` y `--all-users`.

En Linux y macOS no hay asistente: la instalación es el paquete nativo (`instalar.sh` copia a
`~/.local`; el `.app` va a `/Applications`).

## Desde las fuentes

Necesita **Python 3.10–3.15**, **CMake 3.20+**, **Ninja** y un compilador **C11** (MinGW-w64 o
MSVC en Windows, GCC o Clang en Linux, el Clang de Xcode en macOS — con `brew install libomp`
para OpenMP). Las versiones de Python y Qt están fijadas en `ui/requirements*.txt`; las
bibliotecas C están en `third_party`.

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1
    ```

    ```powershell
    .\alpha-pix.cmd
    ```

=== "Linux y macOS"

    ```sh
    tools/alphapix.sh setup
    ```

    ```sh
    ./alpha-pix.sh
    ```

`alpha-pix.cmd` y `./alpha-pix.sh` son el lanzador de desarrollo: recompilan el motor y
ejecutan desde las fuentes, para no abrir un paquete antiguo tras un cambio de código. Cada
script de la raíz tiene su par — `alpha-pix-cli.cmd` y `./alpha-pix-cli.sh` para la línea de
comandos, `build-installer.cmd` y `./build-package.sh` para generar lo que se instala. Los
comandos generales pasan por el conductor: `tools/alphapix.ps1 <comando>` en Windows,
`tools/alphapix.sh <comando>` en los demás; `--help` los lista todos.

### Generar los paquetes

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1
    ```

=== "Linux y macOS"

    ```sh
    ./build-package.sh
    ```

El asistente de Windows se genera con `.\build-installer.cmd`, que escribe
`dist\AlphaPix-Setup-<versión>.exe`.

!!! note "Dónde van los archivos generados"

    Las compilaciones, el entorno de Python, los paquetes, los iconos rasterizados y las
    capturas se crean en `%LOCALAPPDATA%/AlphaPix/workspaces/<identificador-del-proyecto>` en
    Windows, `~/Library/Caches/AlphaPix/...` en macOS y `$XDG_CACHE_HOME/AlphaPix/...` en
    Linux, siempre **fuera del árbol de fuentes**. La excepción es el instalador final, en
    `dist/`. `ALPHAPIX_WORK_DIR` elige otra área externa.
