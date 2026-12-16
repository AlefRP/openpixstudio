# Instalación

OpenPix Studio funciona en **Windows**, **Linux** y **macOS**. La lógica para preparar, compilar,
ejecutar y empaquetar es la misma en los tres (`tools/openpixstudio.py`); cada sistema solo tiene el
envoltorio que localiza Python y pasa los argumentos.

## Paquetes

Cada sistema sale en su propio formato:

| Sistema | Qué recibe |
| --- | --- |
| Windows | `OpenPixStudio.exe` más la carpeta `_internal` (con Python y Qt) y un `.zip`. También hay un asistente: `OpenPixStudio-Setup-<versión>.exe` |
| Linux | La misma carpeta con `openpixstudio.desktop`, icono e `instalar.sh`, comprimida en `.tar.gz` |
| macOS | `OpenPixStudio.app` dentro de un `.dmg` con un acceso directo a `/Applications` |

El ejecutable debe permanecer junto a su carpeta `_internal`.

### El asistente de Windows

El asistente instala para todos los usuarios (`C:\Program Files\OpenPix Studio`, con permiso de
administrador) o solo para usted (`%LOCALAPPDATA%\Programs\OpenPix Studio`, sin administrador).
Crea accesos directos, asocia `.opx` y aparece en *Aplicaciones instaladas*. Al abrirlo de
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
    .\open-pix-studio.cmd
    ```

=== "Linux y macOS"

    ```sh
    tools/openpixstudio.sh setup
    ```

    ```sh
    ./open-pix-studio.sh
    ```

`open-pix-studio.cmd` y `./open-pix-studio.sh` son el lanzador de desarrollo: recompilan el motor y
ejecutan desde las fuentes, para no abrir un paquete antiguo tras un cambio de código. Cada
script de la raíz tiene su par — `open-pix-studio-cli.cmd` y `./open-pix-studio-cli.sh` para la línea de
comandos, `build-installer.cmd` y `./build-package.sh` para generar lo que se instala. Los
comandos generales pasan por el conductor: `tools/openpixstudio.ps1 <comando>` en Windows,
`tools/openpixstudio.sh <comando>` en los demás; `--help` los lista todos.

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
`dist\OpenPixStudio-Setup-<versión>.exe`.

!!! note "Dónde van los archivos generados"

    Las compilaciones, el entorno de Python, los paquetes, los iconos rasterizados y las
    capturas se crean en `%LOCALAPPDATA%/OpenPixStudio/workspaces/<identificador-del-proyecto>` en
    Windows, `~/Library/Caches/OpenPixStudio/...` en macOS y `$XDG_CACHE_HOME/OpenPixStudio/...` en
    Linux, siempre **fuera del árbol de fuentes**. La excepción es el instalador final, en
    `dist/`. `OPENPIXSTUDIO_WORK_DIR` elige otra área externa.
