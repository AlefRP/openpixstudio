# Your workspace

OpenPix Studio keeps your documents where you put them and nothing else. Everything the
program itself needs — what you set in Preferences, the copies it makes while you work, the
record it writes when something goes wrong — lives in the place each system sets aside for
that, and this page says where, so you can back it up, move it to another machine or throw it
away.

## Where things live

The program never invents a folder. It asks the system where settings and application data
belong and uses the answer, which is why the paths differ:

| What | Windows | macOS | Linux |
| --- | --- | --- | --- |
| Preferences | `HKCU\Software\OpenPixStudio\OpenPixStudio` | `~/Library/Preferences/` | `~/.config/OpenPixStudio/` |
| Recovery copies | `%APPDATA%\OpenPixStudio\OpenPixStudio\` | `~/Library/Application Support/OpenPixStudio/` | `~/.local/share/OpenPixStudio/` |
| Crash logs | `%LOCALAPPDATA%\OpenPixStudio\logs\` | `~/Library/Logs/OpenPixStudio/` | `~/.local/state/openpixstudio/logs/` |
| Control file | `%LOCALAPPDATA%\OpenPixStudio\` | `~/Library/Application Support/OpenPixStudio/` | `$XDG_RUNTIME_DIR/openpixstudio/` |

On Windows the preferences are the one thing that is not a file: Qt stores them in the
registry, under the key above — `HKCU` is `HKEY_CURRENT_USER`. On the other two they are a plain text file you can read.

Inside the data folder the name appears twice — `OpenPixStudio/OpenPixStudio` — because the
organisation and the application are both called that, and the copies themselves sit in a
`recuperacao` subfolder of it.

Nothing here holds your images. Deleting any of it costs you settings and unsaved recovery
copies, never a document you have saved yourself.

## What the preferences hold

Preferences has four sections, and a search box, because a setting you cannot find may as well
not exist. Changes apply as you make them — there is no OK button to forget.

**Interface** is the language, the theme and the accent colour. The language applies the next
time you start the program; the window you have open stays as it is, rather than redrawing
itself around you mid-edit. The accent is used sparingly — the active tab, the active tool,
the primary button — so that it marks what you are doing instead of colouring everything.

**Canvas** is snapping: whether points near a line catch on it, within 8 screen pixels, and
which lines count — guides, the grid, the document's own edges. The grid only attracts while
it is showing, so turning it on in View does two things at once.

**Files** is the JPEG quality the Export dialog starts at, how often recovery copies are made,
and the recent files list, with a button to clear it.

**Automation** is a single switch, off until you turn it on: whether the command line may
drive this window. The [automation page](automation.md) describes what that opens up and what
it refuses to do.

## Recovery copies

Every two minutes, each document you have changed since the last copy is written out as an
`.opx` file in the data folder above. The copy does not change your document's path and does
not mark it saved: it is a copy, not a save, and the title bar keeps telling you the truth
about unsaved work.

You can set the interval from one minute to sixty, or turn it off, under Files. Two minutes is
the default because it is short enough that losing that much work is an annoyance rather than a
loss, and long enough that a large document is not being written out constantly.

A document you save or close deletes its own copy. So in ordinary use the folder is empty most
of the time, and what is in it is only what has not been saved yet.

## When the program closes without warning

Each run of the program keeps its own index of copies and holds a lock on it. That is how the
program can tell, at startup, the difference between copies from a run that ended properly and
copies from a run that did not — a crash, a power cut, a forced quit.

If it finds the second kind, it offers them to you:

> OpenPix Studio was closed without saving these documents. Recover the automatic copies?

with three answers. **Recover** opens them as documents, unsaved and named as they were, for
you to look at and save where you want. **Discard** deletes the copies. **Later** leaves them
alone and asks again next time — which is the right answer if you are not sure, because it
costs nothing.

The offer only ever appears when there is something to offer. A clean shutdown leaves nothing
behind to ask about.

## When something goes wrong

A packaged application has no console, so an error with nowhere to go would simply vanish.
Instead, an unhandled error is written to the log folder above, one file per day, and the
program tells you once that it happened rather than opening a window for every error.

The log holds the traceback, the version and the system — what a bug report needs. It holds no
image data and no document contents. A day's log stops at a megabyte and continues in a
numbered file, up to eight of them, so a loop that fails repeatedly cannot fill your disk.

If the program will not start at all, the log is the first place to look, and attaching the
day's file to a [bug report](contributing.md) saves a round of questions.

## Starting over

To put the program back to how it arrived, with the documents you have saved untouched: close
it, delete the preferences — the registry key on Windows, the file on macOS and Linux — and
start it again. It will come up with the default theme, the default language for your system,
an empty recent list, and the automation switch off.

Deleting the data folder as well throws away any recovery copies that are still in it, which
matters only if a document is waiting there to be recovered.
