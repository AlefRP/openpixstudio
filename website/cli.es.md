---
description: >-
  Use OpenPix Studio sin ventana: convierta y exporte imágenes con scripts, repita una acción grabada en una carpeta y comande la ventana abierta por MCP.
---

# Línea de comandos

OpenPix Studio tiene una línea de comandos sin ventana, para guiones, canalizaciones y agentes de
IA.

=== "Windows"

    ```powershell
    .\open-pix-studio-cli.cmd --help
    ```

=== "Linux y macOS"

    ```sh
    ./open-pix-studio-cli.sh --help
    ```

Desde las fuentes es `python -m ui.cli`; dentro del paquete, `openpixstudio-cli`.

## Subcomandos

| Subcomando | Qué hace |
| --- | --- |
| `commands` | Lista los comandos disponibles |
| `describe` | Muestra los parámetros de un comando |
| `info` | Tamaño, capas, canales y guías de un archivo, en JSON |
| `convert` | Abre un archivo y lo exporta en otro formato |
| `run` | Abre o crea un documento, ejecuta comandos y guarda |
| `batch` | Aplica los mismos pasos a cada imagen de una carpeta |
| `serve` | Servidor JSON por línea en stdin/stdout |
| `mcp` | Servidor MCP (stdio) para agentes de IA |

## Ejemplos

Leer la estructura de un archivo:

```sh
./open-pix-studio-cli.sh info foto.opx
```

Convertir entre formatos:

```sh
./open-pix-studio-cli.sh convert foto.psd --out foto.png
```

Ejecutar una secuencia grabada y guardar el resultado:

```sh
./open-pix-studio-cli.sh run foto.opx --script pasos.json --out export.png
```

Aplicar los mismos pasos a una carpeta:

```sh
./open-pix-studio-cli.sh batch ./fotos --script pasos.json --format psd
```

El formato del guion es el mismo JSON que escribe el panel **Acciones**: puede grabar la
secuencia en la ventana y repetirla desde una terminal.

## Dirigir la ventana abierta

Con `--bridge`, los subcomandos `run`, `serve` y `mcp` editan la ventana que ya está abierta
en lugar de crear un documento sin ventana. La ventana tiene que permitirlo antes: active
*Preferencias › Automatización* o inicie la aplicación con `OpenPixStudio --control`.

## Para agentes de IA

`mcp` habla el Model Context Protocol por stdio, así que un agente puede listar los comandos,
inspeccionar un documento y editarlo por el mismo camino validado que usa la interfaz.
`serve` es la opción más sencilla: un objeto JSON por línea a la entrada, uno por línea a la
salida.
