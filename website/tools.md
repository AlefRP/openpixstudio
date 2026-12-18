# Tools

The toolbox runs down the left side of the window. Press a letter to pick a tool, and press it
again to walk through the tools that share that letter; whatever is in your hand is configured
in the options strip under the title bar.

## Select and move

What you select is what the next operation touches. A selection survives a tool change, and
Ctrl+D lets it go.

| Key | Tool | What it does |
| --- | --- | --- |
| `V` | **Move** | Drag to move the active layer. Arrows move it 1 px, Shift+arrows 10 px. |
| `M` | **Rectangular marquee** | Shift adds, Alt subtracts, Shift+Alt intersects. |
| `M` | **Elliptical marquee** | Shift adds, Alt subtracts, Shift+Alt intersects. |
| `L` | **Lasso** | Draw the outline with the mouse; the shape closes when you let go. |
| `L` | **Polygonal lasso** | Click to place corners. Enter or a double click closes it, Esc cancels, Backspace takes one corner back. |
| `L` | **Magnetic lasso** | Click and trace: the lasso follows the edges. Enter closes, Esc cancels, Backspace goes back. |
| `W` | **Quick selection** | Paint over the area and the selection grows to the edges. Alt subtracts. |
| `W` | **Magic wand** | Click to select the colours that are close to the one you clicked. |
| `C` | **Crop** | Drag the area to keep. Enter applies, Esc cancels. |

## Paint and fill

These work on the active layer, inside the selection if there is one. The options strip sets
the tip, the opacity and the blending.

| Key | Tool | What it does |
| --- | --- | --- |
| `B` | **Brush** | Shift+click draws a straight line from the last point. [ and ] change the size. |
| `B` | **Pencil** | A hard tip with no smoothing, which is what pixel art wants. |
| `B` | **Colour replacement** | Swaps the hue and saturation of nearby colours for the foreground colour. |
| `E` | **Eraser** | Erases to transparent. [ and ] change the size. |
| `E` | **Background eraser** | Erases only the colours close to the one under the centre of the tip. |
| `E` | **Magic eraser** | Click to erase the colours close to the one you clicked. |
| `G` | **Paint bucket** | Click to fill the area close in colour with the foreground colour. |
| `G` | **Gradient** | Drag from where the gradient starts to where it ends. |

## Retouch

Each of these reads pixels from one place and writes them in another, so they all want a
source: a sampled point, a selection, or a history state.

| Key | Tool | What it does |
| --- | --- | --- |
| `J` | **Spot healing** | Paint over the blemish; when you let go it is gone, with the texture around it. |
| `J` | **Healing brush** | Alt+click sets the source; the sample takes on the tones of where it lands. |
| `J` | **Patch** | Select the area to fix and drag the selection onto a good one. |
| `J` | **Red eye** | Click the eye, or drag a rectangle around it. |
| `S` | **Clone stamp** | Alt+click sets the source; drag to clone it into the active layer. |
| `S` | **Pattern stamp** | Paints with the chosen pattern (Edit › Define pattern). |
| `Y` | **History brush** | Paints with the pixels of the source state marked in the History panel. |

## Focus and tone

Brushes that change what is already there instead of laying down colour. Keep the strength low
and build the effect up in passes.

| Key | Tool | What it does |
| --- | --- | --- |
| `R` | **Blur** | Softens where it passes; passing again blurs further. |
| `R` | **Sharpen** | Brings out detail where it passes; use very little strength. |
| `R` | **Smudge** | Drags the colour the way a finger drags wet paint. |
| `O` | **Dodge** | Lightens where it passes. Range and exposure are in the options strip. |
| `O` | **Burn** | Darkens where it passes. Range and exposure are in the options strip. |
| `O` | **Sponge** | Saturates or desaturates where it passes. |

## Shapes and paths

Shapes are drawn in the foreground colour on the active layer. The pen draws a path, and the
direct selection reshapes it afterwards.

| Key | Tool | What it does |
| --- | --- | --- |
| `U` | **Rectangle** | Shift for a square, Alt to draw from the centre. |
| `U` | **Ellipse** | Shift for a circle, Alt to draw from the centre. |
| `U` | **Line** | Shift snaps to 45°; the width is in the options strip. |
| `U` | **Polygon** | Drag outwards from the centre. Shift snaps to 15°; sides and star are in the options strip. |
| `P` | **Pen** | Click for a corner, drag for a curve. Enter or a click on the first point closes it, Esc cancels. |
| `A` | **Direct selection** | Drag the shape's points and handles. Alt frees a handle, Delete removes the point. |

## Look around

None of these change a pixel: they change where you are looking, or what colour you are
holding.

| Key | Tool | What it does |
| --- | --- | --- |
| `I` | **Eyedropper** | Click for the foreground colour, Alt+click for the background colour. |
| `H` | **Hand** | Drag to move the view. Holding Space gives you this tool from any other. |
| `Z` | **Zoom** | Click zooms in, Alt+click zooms out, and the mouse wheel works from any tool. |

## Keys that are not tools

**Space** pans the view while you hold it, **X** swaps the foreground and background colours,
**D** restores the default black and white, **T** starts a text box, and **Ctrl+Shift+P** opens
the command palette. The full list is on the [keyboard shortcuts](shortcuts.md) page.

Every one of these is also a command, so the same work can be done without the window: see the
[command line](cli.md).
