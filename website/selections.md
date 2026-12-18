---
description: >-
  Selections in OpenPix Studio: a selection is an 8-bit mask, so edges can be partly selected.
  The marquees, the lasso, the magic wand, colour range, modify, refine, and masks and channels.
---

# Selections

A selection here is not an outline. It is an **8-bit mask the size of the document**: 0 is
outside, 255 is inside, and everything between is partly selected. That single fact explains
most of what follows.

Every edit to pixels — painting, filling, a gradient, an adjustment, a filter, deleting,
cropping — is weighted by that mask:

```text
result = original + (edited − original) × m ÷ 255
```

So a feathered edge is not a trick of the drawing; it is a row of pixels that are genuinely
half selected, and every tool respects it. With no selection at all, the whole image is
editable, and a selection that is empty everywhere counts as no selection.

## Combining

Each selection you make can replace the last one or combine with it:

| Mode | While you start the gesture | What you get |
| --- | --- | --- |
| New | — | `new` |
| Add | Shift | `max(current, new)` |
| Subtract | Alt | `min(current, 255 − new)` |
| Intersect | Shift+Alt | `min(current, new)` |

The options bar has the same four, and the modifier wins while you are dragging. Every
selection command takes the same `mode=replace|add|subtract|intersect`.

## Drawing one

| Tool | Gesture | What it makes |
| --- | --- | --- |
| Rectangular marquee | Drag | A rectangle on the pixel grid |
| Elliptical marquee | Drag | An ellipse inside that rectangle, edge smoothed at 4×4 samples per pixel |
| Lasso | Draw | A polygon closed when you let go |
| Magic wand | Click | The pixels that look like the one you clicked |

A click without a drag, in New mode, clears the selection.

```sh
openpixstudio-cli run photo.png --cmd select.ellipse x=100 y=80 width=400 height=300
```

## Choosing by colour

The magic wand asks one question of every pixel: for **each** of R, G, B and A, is the
difference from the colour you clicked within the tolerance? Tolerance runs from 0 to 255.

- **Contiguous** keeps only the pixels connected to the one you clicked, by their four sides.
  Turn it off and every similar pixel in the image joins in.
- **All layers** samples the composite instead of the active layer.

`select.grow` extends what you have to the neighbouring similar colours; `select.similar` takes
every similar colour in the document at once.

**Colour range** works on the whole image rather than from a click: sample a colour, or ask for
the highlights, the midtones or the shadows, and set a fuzziness from 0 to 200 to say how far
the family reaches.

```sh
openpixstudio-cli run photo.png --cmd select.color_range kind=shadows fuzziness=60
```

## Changing what you have

`select.modify` does the five classic operations, each with an amount up to 500 px:

| Operation | What it does |
| --- | --- |
| `feather` | Softens the edge over that distance |
| `expand`, `contract` | Grows or shrinks the whole selection |
| `border` | Keeps a band along the edge and drops the rest |
| `smooth` | Rounds the corners and drops the specks |

`select.transform` takes the four corners of the selection, so you can scale, rotate or skew
the selection without touching a pixel.

## Refining an edge

`select.refine` is the one for hair and fur, where a hard edge is simply wrong. It looks at the
image inside a radius of up to 250 px to find where the edge really is, then applies smoothing,
feathering, contrast and a shift of the edge inward or outward.

What comes out is yours to choose: the selection again, a **layer mask** on the active layer,
or a **new layer** with the result already cut out.

```sh
openpixstudio-cli run photo.opx --cmd select.refine radius=12 feather=2 output=layer_mask
```

Sending it to a mask or a new layer uses the selection up: there is nothing selected afterwards,
and the commands that need a selection say so rather than doing something surprising.

## Keeping a selection

A selection is a mask, so it saves as one. `select.save_mask` writes it as a PNG, and
`select.load_mask` reads it back — from the file's grey values or from its alpha, inverted if
you ask, combining with what is already selected.

Inside a document, the same crossing goes both ways: `layer.mask operation=add
mode=from_selection` turns the selection into a layer mask, and `layer.mask
operation=to_selection` turns a layer mask back into a selection. Alpha channels hold the ones you want to keep by name.

## The short commands

`select.all`, `select.none`, `select.invert` and `select.reselect` take no settings.
`select.reselect` brings back the last selection you dropped, which is the one that saves an
afternoon.
