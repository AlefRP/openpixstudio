---
description: >-
  How to use OpenPix Studio: the workspace, the tools, layers, groups and masks, selections, adjustments and filters, transform, text and history.
---

# User guide

OpenPix Studio opens a photo, a layered PSD or a blank canvas, and keeps what you do as
layers, masks and history steps you can walk back through. This page goes over the window,
the tools and the operations, and ends with a few complete tasks.

<figure class="op-figure" markdown>
<img class="op-figure__dark" src="../img/app-dark.png" width="1200" height="750" alt="The OpenPix Studio workspace: toolbox on the left, tool options under the title bar, the document in the middle and the Studio panel on the right." loading="lazy">
<img class="op-figure__light" src="../img/app-light.png" width="1200" height="750" alt="The OpenPix Studio workspace: toolbox on the left, tool options under the title bar, the document in the middle and the Studio panel on the right." loading="lazy">
<figcaption>The same workspace in the Ink and Paper themes. The document always sits on the darkest surface of the theme, so the image reads before the interface.</figcaption>
</figure>

## First steps

1. **Open something.** *File → Open image* reads PNG, JPEG, TIFF, PSD and the rest of the
   [supported formats](formats.md); *File → New* starts a blank canvas. Each file gets its
   own tab, and a PSD arrives with its layers intact.
2. **Keep the original.** Duplicate the layer before you paint on it. The copy is what you
   edit; the layer underneath is what you compare against, and what you fall back to.
3. **Change something.** Pick a tool from the toolbox (or press its letter), set it up in the
   options strip under the title bar, and work on the canvas. Adjustments and filters live in
   their own menus and show a live preview before you commit.
4. **Step back when you need to.** Every confirmed gesture is one history step. The history
   panel walks back and forth through them, and an operation that fails validation leaves the
   document exactly as it was.
5. **Save, or export.** *Save project* writes an `.opx` file that keeps the layers, the masks
   and the settings, so you can reopen the work. *Export* writes a finished image — PNG,
   JPEG, TIFF, or a PSD with the layers — without changing what the project points at.

## The workspace

The window has an **integrated title bar** on Windows and Linux (macOS keeps the native frame
and menu bar), a **toolbox** on the left, a **tool options** strip under the title bar,
**tabbed documents** in the middle and the **Studio** panel on the right with colours, layers,
channels, history and the navigator.

Panels can be resized or floated, and the theme and the layout are saved between sessions.
Both themes — **Ink** and **Paper** — use the same colour scheme, inverted.

## Tools

Press a letter to pick a tool, and press it again to cycle through the tools in that group:

| Key | Group |
| --- | --- |
| `V` | Move |
| `M` | Rectangular and elliptical selection |
| `L` | Lasso, polygonal lasso, magnetic lasso |
| `W` | Quick selection, magic wand |
| `C` | Crop |
| `I` | Colour picker |
| `B` | Brush, pencil, colour replacement |
| `E` | Eraser, background eraser, magic eraser |
| `G` | Paint bucket, gradient |
| `S` | Clone stamp, pattern stamp |
| `P` | Pen, direct selection |
| `T` | Text |
| `U` | Rectangle, ellipse, line and polygon shapes |
| `H` | Hand |
| `Z` | Zoom |

Retouching (spot healing, healing brush, patch, red eye), the history brush, blur/sharpen/
smudge and dodge/burn/sponge sit in their own groups in the toolbox.

Other keys: **Space** pans the view, **X** swaps the foreground and background colours, **D**
restores the default colours, and **Ctrl+Shift+P** opens the command palette.

## Layers, groups and masks

Layers carry opacity, one of 27 blend modes, visibility and locking, and can be duplicated,
reordered, merged and offset. Layers can be grouped, ungrouped and moved between groups, up
to 64 levels deep.

**Adjustment layers** are non-destructive: they keep their parameters, take a mask, and are
evaluated while the document is composed, so you can reopen and change them at any time.

Masks come in several shapes: a **layer mask** (reveal all, hide all, or built from the
selection — then inverted, filled, enabled, disabled, loaded as a selection, applied or
deleted), a **clipping mask** that confines a layer to the one below, and the **quick mask**
for painting a selection.

## Selections

Rectangle, ellipse, lasso, polygonal lasso, magnetic lasso, quick selection and magic wand,
all with the combination operators (new, add, subtract, intersect). **Select → Modify** adds
feather, expand, contract and border. A selection can be saved to an alpha channel and loaded
back, and it can be transformed on its own, without touching the pixels.

## Adjustments and filters

81 in total — 24 adjustments and 57 filters — each with a live preview: curves, per-channel
levels, exposure, vibrance, colour balance, black and white, photo filter, temperature,
gradient map, auto tone and contrast, motion blur, median, high pass, diffuse glow, oil paint,
vignette, twirl, pinch, waves, clouds, minimum/maximum, and the blur, noise, pixelate,
distort, render, stylize and video families.

## Transform and text

**Ctrl+T** transforms the active layer: scale, linked proportions, free rotation, offset,
skew, distort and perspective. Transparency and pixels outside the canvas are preserved, and
confirming the gesture records one reversible edit.

**Text** (`T`) stays editable: the layer keeps the string, the installed font, the size,
bold/italic, the colour and the alignment, and can be reopened later. To paint over it, use
Layer → Rasterize.

**Smart objects** keep their source: transform them as often as you like without accumulating
loss, replace the contents, or export the original.

## History, actions and batches

Every confirmed gesture becomes one history step, and a validated failure leaves the document
untouched. The history panel walks back and forth through those steps.

**Actions** record a sequence of operations — adjustments, filters and size changes confirmed
in a dialog — which you can then edit as JSON (the same format the command line scripts use)
and replay on another document, or over a whole folder with **Batch**.

## Common tasks

### Lift a subject out of its background

1. Pick the quick selection or the magic wand (`W`) and go over the subject. The combination
   operators in the options strip add to the selection or take away from it where it
   overshoots.
2. *Select → Refine selection* works the edge: feather it, expand or contract it, so the cut
   does not look like a cut.
3. Turn the selection into a **layer mask** rather than deleting. The pixels stay where they
   are, hidden by the mask, and painting white or black on the mask brings them back or hides
   more — at any point, including tomorrow.

### Correct colour without destroying it

1. Add an **adjustment layer** — curves, levels, hue and saturation, colour balance — instead
   of applying the adjustment to the pixels.
2. It keeps its parameters. *Layer → Edit adjustment layer* reopens the same dialog with the
   values you set, however many steps later.
3. Paint on its mask to decide where it applies, and use *Layer → Create clipping mask* to
   confine it to the layer right below instead of the whole stack.

### Hand the file to someone else

- Keep your own copy as `.opx`: it is the only format that carries everything the project
  knows, history settings included.
- Someone who needs the layers gets a **PSD**: *Export* writes version 1, RGB, 8 bits, with a
  composite other applications can read. Text, fills and shapes go out as pixels — the file
  does not carry the editable source.
- Someone who needs a picture gets **PNG** (sharp edges, transparency) or **JPEG** (photos).

!!! note "Exporting is not saving"

    The project keeps pointing at the `.opx`, so the next *Save* does not overwrite what you
    exported, and the document does not start pointing at the `.psd`.

### Repeat the same edit over a folder

1. *File → Automate → Actions* records a sequence of operations — adjustments, filters,
   size changes confirmed in a dialog.
2. The recording is JSON, and you can edit it by hand. It is the same format the command line
   reads.
3. **Batch** replays it over a folder from the window; `openpixstudio-cli batch` does the same
   thing without opening one. See the [command line](cli.md).

## Where your settings live

Themes, layout, swatches and preferences are kept per user by Qt's own settings store. Builds,
the Python environment, packages and screenshots are written outside the source tree, under
the cache area of each system.
