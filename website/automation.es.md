---
description: >-
  Gobierne OpenPix Studio desde un script o un agente de IA: un servidor JSON por línea, un
  servidor MCP por stdio, y un puente a la ventana ya abierta, cercado por las carpetas que nombre.
---

# Automatización y agentes de IA

Todo comando de la interfaz tiene un id, y todo lo que se hace con el ratón se pide por ese id.
Un agente no gobierna una segunda versión, menor, del programa: pasa por el mismo registro, la
misma validación y el mismo historial, así que un comando que ejecuta es **un paso de deshacer**
que la persona ante el teclado puede revertir.

## Tres puertas de entrada

| Puerta | Qué es | Buena para |
| --- | --- | --- |
| `run`, `batch` | Una sola vez: haga estos pasos, informe, salga | Scripts, tuberías, CI |
| `serve` | Una petición JSON por línea, en stdin y stdout | Un programa que mantiene la sesión abierta |
| `mcp` | Un servidor MCP por stdio | Agentes de IA |

Cualquiera de las tres acepta `--bridge` y trabaja sobre la ventana ya abierta en vez de sobre un
documento sin ventana.

## Una petición por línea

`serve` lee un objeto JSON por línea y responde con uno por línea. La petición es
`{"id", "method", "params"}`; la respuesta es `{"id", "ok": true, "result"}` o `{"id", "ok":
false, "error"}`.

| Método | Qué hace |
| --- | --- |
| `info` | Versión, ABI, cuántos comandos, la lista de herramientas |
| `commands` | El catálogo — filtre por `text`, `group`, `enabled_only` |
| `describe` | Los parámetros y los rangos de un comando |
| `run` | Un comando, por `id` y `params` |
| `batch` | Una lista de pasos, con `stop_on_error` |
| `inspect` | Documentos, colores, herramienta, capas, selección, guías, canales, historial |
| `preview` | Un PNG del lienzo en `png_base64`, `max_side` de 16 a 2048 |
| `quit` | Termina el servidor |

Enviar cinco líneas devuelve cinco:

```json
{"id":1,"ok":true,"result":{"app":"OpenPix Studio","version":"0.1.0","abi":12,"commands":199,…}}
{"id":2,"ok":true,"result":{"document":0,"changed":true}}
{"id":3,"ok":true,"result":{"documents":[{"index":0,"name":"Sem título-1","dirty":false,…}],…}}
{"id":4,"ok":true,"result":{"width":32,"height":24,"png_base64":"iVBORw0KGgo…"}}
{"id":5,"ok":true,"result":null}
```

Un comando que falla se convierte en una respuesta de error. Nunca termina el servidor, y una
petición demasiado grande para aceptarla tampoco.

!!! note "Lo que vuelve no está traducido"

    La capa de automatización queda fuera de las traducciones de la interfaz a propósito, para
    que un id o un nombre nunca cambie bajo un script. Por eso un documento nuevo responde
    `Sem título-1` y una capa de fondo responde `Fundo`, en cualquier idioma en que esté la
    ventana. Trate eso como valor, no como texto para mostrar a su usuario.

## Para un agente de IA

`mcp` habla el Model Context Protocol por stdio — JSON-RPC 2.0, con las versiones 2025-06-18,
2025-03-26 y 2024-11-05 aceptadas.

Ofrece **seis herramientas**, no 199:

| Herramienta | Recibe | Devuelve |
| --- | --- | --- |
| `list_commands` | `text`, `group`, `enabled_only` | id, etiqueta, grupo, si está habilitado ahora |
| `describe_command` | `id` | Los parámetros y un esquema de entrada |
| `run_command` | `id`, `params` | El resultado, `changed`, `status` |
| `run_batch` | `steps`, `stop_on_error` | Un informe por paso |
| `inspect_document` | — | El estado entero de la sesión |
| `preview_document` | `max_side` | Un PNG, como `image/png` |

Es una elección deliberada. Poner 199 herramientas ante un modelo llenaría su contexto con un
catálogo antes de que hubiera leído la tarea; en cambio pide a `list_commands` el puñado que
necesita y a `describe_command` el que va a usar. Los rangos que recibe son los del propio
motor, así que no trabaja con una copia vieja.

Un comando que el motor rechaza vuelve como `isError` con el motivo, que un agente lee y trata,
en vez de como una caída sobre la que tendría que adivinar.

Registrarlo en un cliente queda así:

```sh
claude mcp add openpixstudio -- openpixstudio-cli mcp --read-root ./assets --write-root ./salida
```

## Dentro de la ventana abierta

Con `--bridge`, `run`, `serve` y `mcp` editan el documento que la persona está viendo. El lienzo
se actualiza al final de cada petición, y todo cambio entra en el historial de la propia ventana.

Esto viene **apagado**, y encenderlo es decisión de la persona: *Edición › Preferencias ›
Automatización*, que queda guardado, o `OpenPixStudio --control` solo para esa ejecución.

Encendido, la ventana escucha solo en `127.0.0.1`, en un puerto que elige el sistema, y graba lo
necesario para alcanzarla en `control.json` en la carpeta del usuario — en Windows
`%LOCALAPPDATA%\OpenPixStudio`, en macOS `~/Library/Application Support/OpenPixStudio`, en Linux
`$XDG_RUNTIME_DIR/openpixstudio` o `~/.cache/OpenPixStudio` con permiso 0600.

La contraseña de ese archivo son 32 bytes aleatorios, nueva cada vez que el control se enciende,
y se compara en tiempo constante. Una equivocada cierra la conexión; ocho equivocadas seguidas
apagan el control del todo. Como mucho cuatro conexiones a la vez. Apagarlo, cerrar la ventana o
salir borra el archivo.

### La persona ante el teclado va primero

Un `run` o `batch` por el puente se **rechaza, con el motivo**, mientras hay un diálogo modal
abierto, mientras un botón del ratón está pulsado, o mientras hay una transformación viva en el
lienzo. Un agente no actúa en medio de un gesto.

`doc.close` no cierra un documento con cambios sin guardar — ni con `force`. Esa decisión queda
con la persona de quien es el trabajo.

## Cercar

`serve` y `mcp` reciben peticiones de otro programa, así que leen solo dentro de las carpetas
dadas a `--read-root` y graban solo dentro de `--write-root`, que también queda legible. Ambas se
repiten.

- Una ruta relativa se resuelve dentro de esas carpetas.
- Una ruta absoluta tiene que caer dentro de ellas **después** de resolver los enlaces, así que
  `..` y los enlaces simbólicos no se escapan.
- **Sin ninguna carpeta, no se lee ni se graba archivo alguno.** El agente sigue editando el
  documento que tiene, pero el sistema de archivos sencillamente no está.
- Grabar solo vale para extensiones de imagen y de proyecto.

`run`, `convert`, `info` y `batch` son el otro caso: usted los ejecutó, en su máquina, así que
aceptan sus rutas tal como son.

## Los límites

| Límite | Valor |
| --- | --- |
| Una petición | Hasta 1 MiB por línea; una mayor se rechaza y el servidor continúa |
| Un lote | Hasta 256 pasos |
| Una vista previa | De 16 a 2048 px en el lado mayor |
| Una lista de puntos | Hasta 100 000 |
| Un texto | Hasta 10 000 caracteres |

## Grabar en vez de escribir

El panel **Acciones** graba lo que usted hace en la ventana y lo escribe en el mismo JSON que lee
`--script`. Para la mayoría de las tareas eso gana a escribir pasos a mano: hágalo una vez con el
ratón, guárdelo, y ejecútelo sobre una carpeta con [`batch`](cli.md).
