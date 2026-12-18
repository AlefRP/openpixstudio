---
description: >-
  Drive OpenPix Studio from a script or an AI agent: a line-based JSON server, an MCP server over
  stdio, and a bridge into the window you already have open, fenced in by the folders you name.
---

# Automation and AI agents

Every command in the interface has an id, and everything that can be done with the mouse can be
asked for by that id. An agent is not driving a second, lesser version of the program: it goes
through the same registry, the same validation and the same history, so a command it runs is
**one undo step** the person at the keyboard can take back.

## Three ways in

| Way | What it is | Good for |
| --- | --- | --- |
| `run`, `batch` | One shot: do these steps, report, exit | Scripts, pipelines, CI |
| `serve` | A JSON request per line, on stdin and stdout | A program that keeps a session open |
| `mcp` | An MCP server over stdio | AI agents |

Any of the three can take `--bridge` and work on the window that is already open instead of a
headless document of its own.

## A request per line

`serve` reads one JSON object per line and answers with one per line. A request is
`{"id", "method", "params"}`; an answer is `{"id", "ok": true, "result"}` or `{"id", "ok":
false, "error"}`.

| Method | What it does |
| --- | --- |
| `info` | Version, ABI, how many commands, the tool list |
| `commands` | The catalogue — filter by `text`, `group`, `enabled_only` |
| `describe` | One command's parameters and ranges |
| `run` | One command, by `id` and `params` |
| `batch` | A list of steps, with `stop_on_error` |
| `inspect` | Documents, colours, tool, layers, selection, guides, channels, history |
| `preview` | A PNG of the canvas as `png_base64`, `max_side` from 16 to 2048 |
| `quit` | Ends the server |

Piping five lines in gives five back:

```json
{"id":1,"ok":true,"result":{"app":"OpenPix Studio","version":"0.1.0","abi":12,"commands":199,…}}
{"id":2,"ok":true,"result":{"document":0,"changed":true}}
{"id":3,"ok":true,"result":{"documents":[{"index":0,"name":"Sem título-1","dirty":false,…}],…}}
{"id":4,"ok":true,"result":{"width":32,"height":24,"png_base64":"iVBORw0KGgo…"}}
{"id":5,"ok":true,"result":null}
```

A command that fails becomes an error answer. It never ends the server, and neither does a
request too large to accept.

!!! note "What comes back is not translated"

    The automation layer sits outside the interface's translations on purpose, so that an id or
    a name never changes under a script. That is why a new document answers as `Sem título-1`
    and a background layer as `Fundo`, whatever language the window is running in. Treat these
    as values, not as text to show your user.

## For an AI agent

`mcp` speaks the Model Context Protocol over stdio — JSON-RPC 2.0, with protocol versions
2025-06-18, 2025-03-26 and 2024-11-05 accepted.

It offers **six tools**, not 199:

| Tool | Takes | Gives back |
| --- | --- | --- |
| `list_commands` | `text`, `group`, `enabled_only` | id, label, group, whether it is available now |
| `describe_command` | `id` | The parameters and an input schema |
| `run_command` | `id`, `params` | The result, `changed`, `status` |
| `run_batch` | `steps`, `stop_on_error` | A report per step |
| `inspect_document` | — | The whole state of the session |
| `preview_document` | `max_side` | A PNG, as `image/png` |

That is a deliberate choice. Putting 199 tools in front of a model would fill its context with
a catalogue before it had read the task; instead it asks `list_commands` for the handful it
needs and `describe_command` for the one it is about to use. The ranges it gets back are the
engine's own, so it cannot be working from a stale copy.

A command the engine refuses comes back as `isError` with the reason, which an agent can read
and act on, rather than as a crash it has to guess about.

Registering it with a client looks like this:

```sh
claude mcp add openpixstudio -- openpixstudio-cli mcp --read-root ./assets --write-root ./out
```

## Into the open window

With `--bridge`, `run`, `serve` and `mcp` edit the document the person is looking at. The canvas
updates at the end of each request, and every change lands in the window's own history.

This is **off by default**, and turning it on is the person's decision: *Edit › Preferences ›
Automation*, which is remembered, or `OpenPixStudio --control` for that run only.

Once it is on, the window listens on `127.0.0.1` alone, on a port the system picks, and writes
what is needed to reach it into `control.json` in the user's own folder — on Windows
`%LOCALAPPDATA%\OpenPixStudio`, on macOS `~/Library/Application Support/OpenPixStudio`, on Linux
`$XDG_RUNTIME_DIR/openpixstudio` or `~/.cache/OpenPixStudio` at permission 0600.

The token in that file is 32 random bytes, new every time control is switched on, and it is
compared in constant time. A wrong one closes the connection; eight wrong in a row switch
control off altogether. At most four connections at once. Switching off, closing the window or
quitting deletes the file.

### The person at the keyboard comes first

A bridged `run` or `batch` is **refused, with the reason**, while a modal dialog is open, while
a mouse button is down, or while a transform is live on the canvas. An agent does not get to
act in the middle of a gesture.

`doc.close` will not close a document with unsaved changes — not even with `force`. That
decision stays with the person whose work it is.

## Fencing it in

`serve` and `mcp` take requests from another program, so they read only inside the folders
given to `--read-root` and write only inside `--write-root`, which is readable too. Both repeat.

- A relative path is resolved inside those folders.
- An absolute path has to land inside them **after** links are resolved, so `..` and symlinks do
  not escape.
- **With no roots at all, no file is read and none is written.** The agent can still edit the
  document it has, but the filesystem is simply not there.
- Writing is limited to image and project extensions.

`run`, `convert`, `info` and `batch` are the other case: you ran them yourself, on your own
machine, so they take your paths as they are.

## The limits

| Limit | Value |
| --- | --- |
| One request | Up to 1 MiB per line; a larger one is refused and the server carries on |
| One batch | Up to 256 steps |
| A preview | 16 to 2048 px on the longest side |
| A list of points | Up to 100,000 |
| A string | Up to 10,000 characters |

## Recording instead of writing

The **Actions** panel records what you do in the window and writes it as the same JSON that
`--script` reads. For most jobs that beats writing steps by hand: do it once with the mouse,
save it, and run it over a folder with [`batch`](cli.md).
