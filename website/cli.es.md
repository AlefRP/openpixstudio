---
description: >-
  Use OpenPix Studio sin ventana: lea un archivo, conviértalo, ejecute una secuencia grabada,
  repítala en una carpeta y gobierne la ventana abierta desde un script o un agente de IA.
---

# Línea de comandos

Todo lo que hace la ventana es un comando, y todo comando se ejecuta sin la ventana. Para eso
está: convertir y exportar desde un script, repetir una secuencia grabada sobre una carpeta, y
dejar que un agente de IA edite un documento por el mismo camino validado que usa la interfaz.

=== "Windows"

    ```powershell
    .\open-pix-studio-cli.cmd --help
    ```

=== "Linux y macOS"

    ```sh
    ./open-pix-studio-cli.sh --help
    ```

Desde las fuentes es `python -m ui.cli`; dentro de un paquete es `openpixstudio-cli`, que es el
nombre usado en los ejemplos de abajo.

| Subcomando | Qué hace |
| --- | --- |
| `commands` | Lista todos los comandos, por grupo |
| `describe` | Los ajustes de un comando, con sus rangos |
| `info` | Tamaño, capas, canales y guías de un archivo, en JSON |
| `convert` | Lee un archivo y lo graba en otro formato |
| `run` | Abre o crea un documento, ejecuta comandos, graba el resultado |
| `batch` | Aplica los mismos pasos a cada imagen de una carpeta |
| `serve` | Una petición JSON por línea, en stdin y stdout |
| `mcp` | Un servidor MCP por stdio, para agentes de IA |

## Encontrar el camino

`commands` imprime los 199 comandos agrupados como los menús — ajuste, capa, canales, color,
documento, edición, ver, herramienta, filtro, guías, historial, imagen, selección:

```sh
openpixstudio-cli commands
```

`describe` dice entonces qué acepta uno de ellos. Los rangos son los del propio motor, así que
esta es la respuesta siempre al día:

```sh
openpixstudio-cli describe effect.levels
```

Responde con el nombre y el grupo del comando, y luego una línea por ajuste: la clave que usted
pasa, el tipo, si es opcional, y el rango o la lista de valores que acepta. Para los niveles,
eso es el canal, los tres puntos de entrada y salida y la gama. Añada `--json` para recibir lo
mismo como esquema, que es lo que quiere un script.

## Mirar un archivo

`info` lee un archivo e informa su estructura en JSON — el tamaño, la resolución, y cada capa
con su tipo, límites, modo de fusión, opacidad, máscara y si está recortada:

```sh
openpixstudio-cli info foto.psd
```

## Convertir un archivo

`convert` recibe una entrada y una salida; el formato sigue la extensión de la salida:

```sh
openpixstudio-cli convert foto.psd foto.png
```

Redimensiona y recodifica por el camino:

| Opción | Qué hace |
| --- | --- |
| `--quality 1-100` | Calidad del JPEG |
| `--width`, `--height` | Tamaño final; dar uno solo mantiene la proporción |
| `--resample` | `bicubic` (el predeterminado), `bilinear` o `nearest` |
| `--opaque` | Aplana sobre blanco, para un formato sin alfa |
| `--depth 8` o `16` | Bits por canal en el archivo (16 para `.png`, `.tif`, `.psd`) |

```sh
openpixstudio-cli convert foto.psd web.jpg --quality 85 --width 1600
```

## Ejecutar pasos en un documento

`run` abre un archivo — o crea uno con `--new` —, aplica comandos en orden y graba lo que sale.
`--cmd` recibe el comando y sus ajustes como `clave=valor`, y se repite:

```sh
openpixstudio-cli run foto.png --cmd effect.gaussian_blur radius=4 --out suave.png
```

```sh
openpixstudio-cli run --new 1024x768:transparent --cmd effect.clouds --out cielo.png
```

El fondo de un documento nuevo es `white`, `black`, `transparent`, `foreground` o `background`.

| Opción | Qué hace |
| --- | --- |
| `--script` | Un archivo JSON de pasos, en vez de repetir `--cmd` |
| `--out` | Exporta el resultado como imagen |
| `--save` | Guarda el proyecto en `.opx`, con las capas intactas |
| `--keep-going` | Sigue tras un paso que falla |
| `--quiet` | Sin informe JSON; el código de salida es la respuesta |
| `--bridge` | Edita la ventana que ya está abierta |

El script es una lista de pasos, y es el mismo JSON que graba el panel **Acciones** — así que
puede grabar una secuencia en la ventana y repetirla desde una terminal:

```json
[
  {"id": "effect.levels", "params": {"in_black": 12, "gamma": 1.1}},
  {"id": "effect.unsharp_mask", "params": {"amount": 60, "radius": 1.2}}
]
```

## Una carpeta a la vez

`batch` ejecuta el mismo script sobre cada imagen de una carpeta. Las carpetas de entrada y de
salida se nombran, y la de salida se crea si no está:

```sh
openpixstudio-cli batch --script pasos.json --in ./fotos --out ./listas --format jpg
```

| Opción | Qué hace |
| --- | --- |
| `--format` | Formato de salida; sin él, cada archivo conserva el suyo |
| `--suffix` | Añadido al nombre. Escriba `--suffix=-web` cuando empiece por guion |
| `--in-place` | Permite que `--out` sea la misma carpeta que `--in` |

Informa una línea por archivo, así que un fallo dice cuál era la imagen y deja el resto en paz.

## Qué dice el código de salida

`0` es éxito, `1` es un paso o un archivo que falló, y `2` es una petición equivocada antes de
leer nada — un comando desconocido, un ajuste fuera de rango, una carpeta que no está. Con
`--quiet`, el código de salida es la respuesta entera.

## Gobernar la ventana abierta

Con `--bridge`, `run`, `serve` y `mcp` editan el documento de la ventana que ya está abierta en
vez de empezar uno sin ventana. Todo cambio entra en el historial, así que se deshace como
cualquier otro.

La ventana tiene que permitirlo antes: active *Edición › Preferencias › Automatización*, o
inicie el programa con `OpenPixStudio --control`.

## Para agentes de IA

`mcp` habla el Model Context Protocol por stdio, así que un agente puede listar los comandos,
leer un documento y editarlo — por la misma validación por la que pasa la interfaz, que es lo
que impide que una petición equivocada corrompa un documento. `serve` es la versión simple de lo
mismo: un objeto JSON por línea a la entrada, uno por línea a la salida.

Ambos aceptan `--read-root` y `--write-root`, cada uno repetible, que limitan el agente a las
carpetas que usted nombre:

```sh
openpixstudio-cli mcp --read-root ./assets --write-root ./salida
```

Una carpeta dada a `--write-root` también queda legible. Sin ninguna raíz, el servidor trabaja
donde alcance el proceso, así que nombrarlas es la diferencia entre un asistente y una mano
suelta.
