# Adjustments and filters

The engine carries **81 adjustments and filters**. An adjustment changes tone and colour; a
filter changes the pixels themselves. Both work on the active layer, inside the selection when
there is one, both show a live preview before you commit, and each confirmed one is a single
history step.

Every entry below is also a command. `openpixstudio-cli describe effect.<name>` lists its
settings with their ranges, and `run` applies it without opening the window — see the [command
line](cli.md).

## Adjustments

Tone and colour, from the two sliders of brightness and contrast to the 38 settings of
selective colour. **Colour lookup** also lives here, which reads a `.cube` file and applies it
as a grade (`effect.color_lookup`).

| Effect | Settings | Command |
| --- | --- | --- |
| **Brightness/Contrast** | 2 | `effect.brightness_contrast` |
| **Levels** | 6 | `effect.levels` |
| **Curves** | a curve | `effect.curves` |
| **Exposure** | 3 | `effect.exposure` |
| **Vibrance** | 2 | `effect.vibrance` |
| **Hue/Saturation** | 4 | `effect.hue_saturation` |
| **Colour balance** | 5 | `effect.color_balance` |
| **Black and white** | 8 | `effect.black_white` |
| **Photo filter** | 3 | `effect.photo_filter` |
| **Temperature and tint** | 2 | `effect.temperature` |
| **Channel mixer** | 18 | `effect.channel_mixer` |
| **Selective colour** | 38 | `effect.selective_color` |
| **Invert** | applies at once | `effect.invert` |
| **Posterize** | 1 | `effect.posterize` |
| **Threshold** | 1 | `effect.threshold` |
| **Gradient map** | 1 + colours | `effect.gradient_map` |
| **Desaturate** | applies at once | `effect.desaturate` |
| **Replace colour** | 5 | `effect.replace_color` |
| **Shadows/Highlights** | 8 | `effect.shadows_highlights` |
| **HDR toning** | 7 | `effect.hdr_toning` |
| **Equalize** | applies at once | `effect.equalize` |
| **Auto tone** | applies at once | `effect.auto_tone` |
| **Auto contrast** | applies at once | `effect.auto_contrast` |
| **Auto colour** | applies at once | `effect.auto_color` |

## Blur

Ten ways of losing detail on purpose, from a plain Gaussian radius to a lens with its own
aperture, and the depth-of-field fakes that tilt-shift and iris blur are.

| Effect | Settings | Command |
| --- | --- | --- |
| **Gaussian blur** | 1 | `effect.gaussian_blur` |
| **Box blur** | 1 | `effect.box_blur` |
| **Motion blur** | 2 | `effect.motion_blur` |
| **Average** | applies at once | `effect.average` |
| **Radial blur** | 4 | `effect.radial_blur` |
| **Surface blur** | 2 | `effect.surface_blur` |
| **Smart blur** | 3 | `effect.smart_blur` |
| **Lens blur** | 5 | `effect.lens_blur` |
| **Tilt-shift** | 5 | `effect.tilt_shift` |
| **Iris blur** | 6 | `effect.iris_blur` |

## Sharpen

Sharpening is contrast at the edges. Unsharp mask gives you the radius and the threshold; smart
sharpen adds what kind of blur it is undoing.

| Effect | Settings | Command |
| --- | --- | --- |
| **Sharpen** | 1 | `effect.sharpen` |
| **Unsharp mask** | 3 | `effect.unsharp_mask` |
| **Smart sharpen** | 6 | `effect.smart_sharpen` |

## Noise

Adding grain, and taking it away. Dust and scratches and despeckle go after specks; reduce
noise works on the channels.

| Effect | Settings | Command |
| --- | --- | --- |
| **Add noise** | 3 | `effect.add_noise` |
| **Median** | 1 | `effect.median` |
| **Reduce noise** | 4 | `effect.reduce_noise` |
| **Dust and scratches** | 2 | `effect.dust_scratches` |
| **Despeckle** | applies at once | `effect.despeckle` |

## Pixelate

Clumping pixels into bigger shapes: squares, crystals, dots, halftone screens.

| Effect | Settings | Command |
| --- | --- | --- |
| **Pixelate** | 1 | `effect.pixelate` |
| **Colour halftone** | 4 | `effect.color_halftone` |
| **Crystallize** | 1 | `effect.crystallize` |
| **Facet** | applies at once | `effect.facet` |
| **Fragment** | applies at once | `effect.fragment` |
| **Mezzotint** | 1 | `effect.mezzotint` |
| **Pointillize** | 1 + colours | `effect.pointillize` |

## Stylize

Effects that leave the photograph behind: edges, relief, oil paint, a vignette, wind.

| Effect | Settings | Command |
| --- | --- | --- |
| **Find edges** | applies at once | `effect.find_edges` |
| **Emboss** | 3 | `effect.emboss` |
| **Diffuse glow** | 3 | `effect.glow` |
| **Oil paint** | 1 | `effect.oil_paint` |
| **Solarize** | applies at once | `effect.solarize` |
| **Vignette** | 3 | `effect.vignette` |
| **Diffuse** | 1 | `effect.diffuse` |
| **Extrude** | 5 | `effect.extrude` |
| **Tiles** | 3 + colours | `effect.tiles` |
| **Trace contour** | 2 | `effect.trace_contour` |
| **Wind** | 2 | `effect.wind` |

## Distort

The pixels stay, the geometry moves: twirls, waves, polar coordinates, a sphere.

| Effect | Settings | Command |
| --- | --- | --- |
| **Twirl** | 1 | `effect.twirl` |
| **Pinch** | 1 | `effect.pinch` |
| **Wave** | 3 | `effect.wave` |
| **Polar coordinates** | 1 | `effect.polar_coordinates` |
| **Ripple** | 2 | `effect.ripple` |
| **Shear** | 2 | `effect.shear` |
| **Spherize** | 2 | `effect.spherize` |
| **Zigzag** | 3 | `effect.zigzag` |

## Render

These draw rather than change: clouds, fibres, a lens flare, lighting with its nine settings.

| Effect | Settings | Command |
| --- | --- | --- |
| **Clouds** | 3 + colours | `effect.clouds` |
| **Difference clouds** | 3 + colours | `effect.difference_clouds` |
| **Fibres** | 2 + colours | `effect.fibers` |
| **Lens flare** | 4 | `effect.lens_flare` |
| **Lighting effects** | 9 | `effect.lighting` |

## Other

The toolbox of the toolbox: high pass, offset, minimum and maximum, and a custom convolution
you write yourself in a 5×5 kernel.

| Effect | Settings | Command |
| --- | --- | --- |
| **High pass** | 1 | `effect.high_pass` |
| **Offset** | 3 | `effect.offset` |
| **Minimum** | 1 | `effect.minimum` |
| **Maximum** | 1 | `effect.maximum` |
| **HSB/HSL** | 1 | `effect.hsb_hsl` |
| **Custom** | 27 | `effect.custom` |

## Video

Two old acquaintances from interlaced footage.

| Effect | Settings | Command |
| --- | --- | --- |
| **NTSC colours** | applies at once | `effect.ntsc_colors` |
| **De-interlace** | 2 | `effect.deinterlace` |

Layer styles, gradients, text and the liquify tool are not in this list: they are their own
dialogs, and the [user guide](user-guide.md) walks through them.
