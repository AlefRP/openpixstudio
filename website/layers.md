---
description: >-
  Layers in OpenPix Studio: pixels, groups, adjustment and fill layers, masks and clipping
  masks, layer styles, shapes, smart objects, and the rules the engine applies to all of them.
---

# Layers and masks

A document is a stack. Every layer in it is one of four kinds — **pixels**, a **group**, an
**adjustment** or a **fill** — and the things that look like more kinds, such as text, a shape
or a smart object, are pixel layers that kept the source they were made from.

## What every layer has

| Property | What it is |
| --- | --- |
| Name | Up to 64 characters |
| Visible | Hidden layers leave the composite entirely |
| Locked | Refuses painting, filters, adjustments and moving |
| Opacity | 0 to 1 |
| Blend mode | One of 27 |

The blend modes are Normal and Dissolve; Darken, Multiply, Colour burn, Linear burn and Darker
colour; Lighten, Screen, Colour dodge, Linear dodge and Lighter colour; Overlay, Soft light,
Hard light, Vivid light, Linear light, Pin light and Hard mix; Difference, Exclusion, Subtract
and Divide; and Hue, Saturation, Colour and Luminosity.

```sh
openpixstudio-cli run photo.opx --cmd layer.set index=1 opacity=0.6 blend=multiply
```

!!! note "Blend modes go by id, not by the name on screen"

    `layer.set blend=` takes the engine's own id — `multiply`, `soft-light`, `color-burn`,
    hyphenated — which is also what a project file stores, so it means the same thing in every
    language the interface runs in. The name the panel shows is not a value: `blend=Multiply`
    is refused, and the error lists the ids. `describe layer.set` lists all 27, and the same
    set serves `edit.fill`, `edit.stroke` and the two blend settings of `layer.style`.

    Mind the hyphen — `soft-light`, never `soft_light` — because a blend mode is one of the
    few ids written into the project file **as text**, so the spelling is the format's and
    cannot change without breaking files already saved. A layer style's id never reaches the
    file (styles are stored as numbers), which is why that one keeps the underscore the rest
    of the command surface uses: `drop_shadow`, `color_overlay`.

## Groups

A group holds layers and is itself a layer: it has its own opacity, blend mode and mask, and
hiding it hides everything inside. Groups nest **up to 64 levels deep**.

| Command | What it does |
| --- | --- |
| `layer.group` | Puts the layer in a new group |
| `layer.ungroup` | Dissolves the group, keeping the layers |
| `layer.move_into_group` | Moves a layer into the group you name |
| `layer.move_out_of_group` | Takes it back out, above the group |

A group composites as a unit, which is what makes its opacity mean something different from the
opacity of each layer in it.

## Masks

A mask hides part of a layer without deleting anything: black hides, white shows, and the greys
in between are partial. The one command covers the whole life of a mask.

| Operation | What it does |
| --- | --- |
| `add` | Gives the layer a mask — `reveal_all`, `hide_all` or `from_selection` |
| `remove` | Throws the mask away, leaving the pixels alone |
| `apply` | Bakes the mask into the pixels, then removes it |
| `invert` | Swaps what is hidden for what is shown |
| `enable`, `disable` | Turns the mask off without losing it |
| `fill` | Fills it with a value from 0 to 255 |
| `to_selection` | Loads the mask back as the selection |

```sh
openpixstudio-cli run photo.opx --cmd layer.mask operation=add mode=from_selection
```

## Clipping masks

A clipped layer only shows where the layer below it has pixels. It is the way to paint or
adjust inside a shape without touching it.

The rules are worth knowing, because they decide what you get:

- The base is the **nearest sibling below** — in the same group — that is not itself clipped.
  Several clipped layers in a row share one base.
- A group, a pixel layer or a fill layer can be a base. **An adjustment layer cannot**: layers
  clipped above one behave like ordinary layers.
- Clipped layers **inherit the base's opacity and blend mode**, and hiding the base hides the
  whole set.
- With no sibling below it, the layer shows unclipped and the command is refused.

Merging a clipped layer down onto its own base applies the clip. Merging an ordinary layer onto
a clipped one is refused, because the image would change.

## Adjustment layers

An adjustment layer applies a correction to everything beneath it, and stays editable. There
are 24 of them: brightness and contrast, levels, curves, exposure, vibrance, hue and
saturation, colour balance, black and white, photo filter, temperature, channel mixer,
selective colour, invert, posterize, threshold, gradient map, desaturate, replace colour,
shadows and highlights, HDR toning, equalize, and the three automatic ones — tone, contrast and
colour.

```sh
openpixstudio-cli run photo.opx --cmd layer.new_adjustment effect=curves
```

Clip it to limit it to one layer, or paint its mask to limit it to a region.

## Fill layers

A fill layer is a solid colour, a gradient or a pattern, kept as a specification rather than as
pixels you have to redo. If there is a selection when you make one, the selection becomes its
mask.

A gradient has five shapes — linear, radial, angular, reflected and diamond — an angle (0° runs
left to right, 90° bottom to top), a scale from 10% to 1000%, up to 16 colour stops, and a
reverse switch.

`layer.new_fill` takes `gradient=linear|radial|angular|reflected|diamond` — ids again, and the
same in every language.

A fill layer is always the size of the canvas. For compositing, thumbnails and merges it counts
as a pixel layer, but painting, effects, moving and transforming refuse it — `layer.rasterize`
turns it into an ordinary layer with the pixels it has now.

## Layer styles

Nine effects can be attached to a layer and changed at any time: drop shadow, inner shadow,
outer glow, inner glow, bevel, satin, colour overlay, gradient overlay and stroke. Each has its
own blend mode, opacity, colour, angle, distance, spread and size, and the pair of **blend if**
sliders decides which tones of the layer and of what is under it take part.

`layer.style_clear` removes them. `layer.style_bake` writes them into a copy of the pixels,
which is what exporting to a flat format does anyway — it leaves the open document untouched.

## Shapes, paths and text

`layer.shape` makes a rectangle, an ellipse, a polygon (3 to 100 sides, with a star setting), a
line or a free path. `layer.path` reads the anchors and handles back in document coordinates,
and `layer.set_path` replaces them in one undoable step. `layer.text` writes a text layer with
its family, size, weight, colour and alignment.

All of them stay editable until you rasterize them.

## Smart objects

`layer.to_smart` wraps a layer so that scaling and rotating it always go back to the original
instead of degrading what is on screen. `smart.replace` swaps the contents for another file,
keeping the transform; `smart.export` writes the original back out.

## Several layers at once

`layer.pick` chooses a set of layers by index and says which one is active. With a set picked:

| Command | What it does |
| --- | --- |
| `layer.link`, `layer.unlink` | Makes them move together, or stops it |
| `layer.align_picked` | Left, horizontal centre, right, top, vertical centre, bottom |
| `layer.distribute` | Spaces them evenly along one of those six |
| `layer.delete_picked` | Deletes them all in one step of the history |

`layer.align` does the same for one layer against the selection, or against the document when
there is none.

## Moving and transforming

`layer.transform` scales from 0.001× to 100×, rotates up to a full turn either way, and offsets
by up to 80000 px. `layer.transform_quad` takes the four corners instead, which is how you get
a distortion or a perspective. `layer.liquify` pushes pixels around with a brush — push,
reconstruct, twirl either way, pucker or bloat.

While a transform is still live, the engine keeps reading the layer as it was and only writes
pixels when you confirm — so nudging the handles a dozen times costs the image nothing. Once
confirmed, the pixels are the pixels: it is the smart object above that keeps the original for
the next time.
