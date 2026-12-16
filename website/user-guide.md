---
description: >-
  How to use OpenPix Studio: the workspace, the tools, layers, groups and masks, selections, adjustments and filters, transform, text and history.
---

# User guide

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

## Where your settings live

Themes, layout, swatches and preferences are kept per user by Qt's own settings store. Builds,
the Python environment, packages and screenshots are written outside the source tree, under
the cache area of each system.
