---
description: >-
  Use OpenPix Studio without a window: convert and export images from scripts, replay a recorded action over a folder, and drive the open window over MCP.
---

# Command line

OpenPix Studio has a windowless command line for scripts, pipelines and AI agents.

=== "Windows"

    ```powershell
    .\open-pix-studio-cli.cmd --help
    ```

=== "Linux and macOS"

    ```sh
    ./open-pix-studio-cli.sh --help
    ```

From the sources it is `python -m ui.cli`; inside a package it is `openpixstudio-cli`.

## Subcommands

| Subcommand | What it does |
| --- | --- |
| `commands` | Lists the available commands |
| `describe` | Shows the parameters of one command |
| `info` | Size, layers, channels and guides of a file, as JSON |
| `convert` | Opens a file and exports it in another format |
| `run` | Opens or creates a document, runs commands and writes the result |
| `batch` | Applies the same steps to every image in a folder |
| `serve` | A line-based JSON server on stdin/stdout |
| `mcp` | An MCP server (stdio) for AI agents |

## Examples

Read a file's structure:

```sh
./open-pix-studio-cli.sh info photo.opx
```

Convert between formats:

```sh
./open-pix-studio-cli.sh convert photo.psd --out photo.png
```

Run a recorded sequence of steps and save the result:

```sh
./open-pix-studio-cli.sh run photo.opx --script steps.json --out export.png
```

Apply the same steps to a folder:

```sh
./open-pix-studio-cli.sh batch ./photos --script steps.json --format psd
```

The script format is the same JSON that the **Actions** panel writes, so you can record a
sequence in the window and replay it from a terminal.

## Driving an open window

With `--bridge`, the `run`, `serve` and `mcp` subcommands edit the window that is already
open instead of starting a headless document. The window has to allow it first: turn on
*Preferences › Automation*, or start the application with `OpenPixStudio --control`.

## For AI agents

`mcp` speaks the Model Context Protocol over stdio, so an agent can list the commands,
inspect a document and edit it through the same validated path the interface uses. `serve`
is the simpler option: one JSON object per line in, one per line out.
