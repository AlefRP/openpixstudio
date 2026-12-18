---
description: >-
  Use OpenPix Studio without a window: inspect a file, convert it, run a recorded sequence of
  steps, repeat it over a folder, and drive the open window from a script or an AI agent.
---

# Command line

Everything the window does is a command, and every command can be run without the window. That
is what this is for: converting and exporting from a script, replaying a recorded sequence over
a folder, and letting an AI agent edit a document through the same validated path the interface
uses.

=== "Windows"

    ```powershell
    .\open-pix-studio-cli.cmd --help
    ```

=== "Linux and macOS"

    ```sh
    ./open-pix-studio-cli.sh --help
    ```

From the sources it is `python -m ui.cli`; inside a package it is `openpixstudio-cli`, which is
the name used in the examples below.

| Subcommand | What it does |
| --- | --- |
| `commands` | Lists every command, by group |
| `describe` | The settings of one command, with their ranges |
| `info` | Size, layers, channels and guides of a file, as JSON |
| `convert` | Reads a file and writes it in another format |
| `run` | Opens or creates a document, runs commands, writes the result |
| `batch` | Applies the same steps to every image in a folder |
| `serve` | One JSON request per line, on stdin and stdout |
| `mcp` | An MCP server over stdio, for AI agents |

## Finding your way around

`commands` prints the 199 commands grouped the way the menus are — adjustment, layer, channels,
colour, document, edit, view, tool, filter, guides, history, image, selection:

```sh
openpixstudio-cli commands
```

`describe` then says what one of them takes. The ranges are the engine's own, so this is the
answer that is always current:

```sh
openpixstudio-cli describe effect.levels
```

It answers with the command's name and group, then one line per setting: the key you pass, its
type, whether it is optional, and the range or the list of values it accepts. For levels that
is the channel, the three input and output points and the gamma. Add `--json` to get the same
thing as a schema, which is what a script wants.

## Looking at a file

`info` reads a file and reports its structure as JSON — the size, the resolution, and every
layer with its kind, bounds, blend mode, opacity, mask and whether it is clipped:

```sh
openpixstudio-cli info photo.psd
```

## Converting one file

`convert` takes an input and an output; the format follows the output's extension:

```sh
openpixstudio-cli convert photo.psd photo.png
```

It can resize and re-encode on the way:

| Option | What it does |
| --- | --- |
| `--quality 1-100` | JPEG quality |
| `--width`, `--height` | Final size; giving one keeps the proportion |
| `--resample` | `bicubic` (the default), `bilinear` or `nearest` |
| `--opaque` | Flattens onto white, for a format with no alpha |
| `--depth 8` or `16` | Bits per channel in the file (16 for `.png`, `.tif`, `.psd`) |

```sh
openpixstudio-cli convert photo.psd web.jpg --quality 85 --width 1600
```

## Running steps on a document

`run` opens a file — or creates one with `--new` — applies commands in order and writes what
comes out. `--cmd` takes the command and its settings as `key=value`, and repeats:

```sh
openpixstudio-cli run photo.png --cmd effect.gaussian_blur radius=4 --out soft.png
```

```sh
openpixstudio-cli run --new 1024x768:transparent --cmd effect.clouds --out sky.png
```

The background of a new document is `white`, `black`, `transparent`, `foreground` or
`background`.

| Option | What it does |
| --- | --- |
| `--script` | A JSON file of steps, instead of repeating `--cmd` |
| `--out` | Exports the result as an image |
| `--save` | Saves the project as `.opx`, with the layers intact |
| `--keep-going` | Carries on after a step that fails |
| `--quiet` | No JSON report; the exit code is the answer |
| `--bridge` | Edits the window that is already open |

The script is a list of steps, and it is the same JSON the **Actions** panel writes — so you
can record a sequence in the window and replay it from a terminal:

```json
[
  {"id": "effect.levels", "params": {"in_black": 12, "gamma": 1.1}},
  {"id": "effect.unsharp_mask", "params": {"amount": 60, "radius": 1.2}}
]
```

## A folder at a time

`batch` runs the same script over every image in a folder. The input and the output folders are
named, and the output folder is created if it is not there:

```sh
openpixstudio-cli batch --script steps.json --in ./photos --out ./ready --format jpg
```

| Option | What it does |
| --- | --- |
| `--format` | Output format; without it, each file keeps its own |
| `--suffix` | Added to the name. Write `--suffix=-web` when it starts with a dash |
| `--in-place` | Allows `--out` to be the same folder as `--in` |

It reports one line per file, so a failure says which image it was and leaves the rest alone.

## What the exit code means

`0` is success, `1` is a step or a file that failed, and `2` is a request that was wrong before
anything was read — an unknown command, a setting out of range, a folder that is not there.
With `--quiet`, the exit code is the whole answer.

## Driving the open window

With `--bridge`, `run`, `serve` and `mcp` edit the document in the window that is already open
instead of starting a headless one. Every change lands in the history, so it can be undone like
any other.

The window has to allow it first: turn on *Edit › Preferences › Automation*, or start the
application with `OpenPixStudio --control`.

## For AI agents

`mcp` speaks the Model Context Protocol over stdio, so an agent can list the commands, inspect
a document and edit it — through the same validation the interface goes through, which is what
keeps a wrong request from corrupting a document. `serve` is the plain version of the same
thing: one JSON object per line in, one per line out.

Both take `--read-root` and `--write-root`, each repeatable, which limit the agent to the
folders you name:

```sh
openpixstudio-cli mcp --read-root ./assets --write-root ./out
```

A folder given to `--write-root` is readable as well. With no roots at all, the server works
wherever the process can, so naming them is the difference between an assistant and a free
hand.
