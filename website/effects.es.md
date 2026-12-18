# Ajustes y filtros

El motor trae **81 ajustes y filtros**. Un ajuste cambia el tono y el color; un filtro cambia
los píxeles en sí. Ambos trabajan en la capa activa, dentro de la selección cuando la hay,
ambos muestran una vista previa en vivo antes de confirmar, y cada uno confirmado es un solo
paso del historial.

Cada entrada de abajo también es un comando. `openpixstudio-cli describe effect.<nombre>` lista
sus ajustes con sus rangos, y `run` lo aplica sin abrir la ventana — vea la [línea de
comandos](cli.md).

## Ajustes

Tono y color, desde los dos controles de brillo y contraste hasta los 38 ajustes del color
selectivo. La **consulta de colores** también vive aquí: lee un archivo `.cube` y lo aplica
como corrección (`effect.color_lookup`).

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Brillo/Contraste** | 2 | `effect.brightness_contrast` |
| **Niveles** | 6 | `effect.levels` |
| **Curvas** | una curva | `effect.curves` |
| **Exposición** | 3 | `effect.exposure` |
| **Intensidad** | 2 | `effect.vibrance` |
| **Tono/Saturación** | 4 | `effect.hue_saturation` |
| **Equilibrio de color** | 5 | `effect.color_balance` |
| **Blanco y negro** | 8 | `effect.black_white` |
| **Filtro de fotos** | 3 | `effect.photo_filter` |
| **Temperatura y matiz** | 2 | `effect.temperature` |
| **Mezclador de canales** | 18 | `effect.channel_mixer` |
| **Color selectivo** | 38 | `effect.selective_color` |
| **Invertir** | aplica directo | `effect.invert` |
| **Posterizar** | 1 | `effect.posterize` |
| **Umbral** | 1 | `effect.threshold` |
| **Mapa de degradado** | 1 + colores | `effect.gradient_map` |
| **Desaturar** | aplica directo | `effect.desaturate` |
| **Reemplazar color** | 5 | `effect.replace_color` |
| **Sombras/Iluminaciones** | 8 | `effect.shadows_highlights` |
| **Tonos HDR** | 7 | `effect.hdr_toning` |
| **Ecualizar** | aplica directo | `effect.equalize` |
| **Tono automático** | aplica directo | `effect.auto_tone` |
| **Contraste automático** | aplica directo | `effect.auto_contrast` |
| **Color automático** | aplica directo | `effect.auto_color` |

## Desenfoque

Diez maneras de perder detalle a propósito, desde un radio gaussiano simple a una lente con su
propia abertura, y las profundidades de campo falsas que producen la inclinación-desplazamiento
y el desenfoque de iris.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Desenfoque gaussiano** | 1 | `effect.gaussian_blur` |
| **Desenfoque de caja** | 1 | `effect.box_blur` |
| **Desenfoque de movimiento** | 2 | `effect.motion_blur` |
| **Promedio** | aplica directo | `effect.average` |
| **Desenfoque radial** | 4 | `effect.radial_blur` |
| **Desenfoque de superficie** | 2 | `effect.surface_blur` |
| **Desenfoque inteligente** | 3 | `effect.smart_blur` |
| **Desenfoque de lente** | 5 | `effect.lens_blur` |
| **Inclinación-desplazamiento** | 5 | `effect.tilt_shift` |
| **Desenfoque de iris** | 6 | `effect.iris_blur` |

## Enfoque

El enfoque es contraste en los bordes. La máscara de enfoque da el radio y el umbral; el
enfoque inteligente añade qué desenfoque está deshaciendo.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Enfocar** | 1 | `effect.sharpen` |
| **Máscara de enfoque** | 3 | `effect.unsharp_mask` |
| **Enfoque inteligente** | 6 | `effect.smart_sharpen` |

## Ruido

Poner grano, y quitarlo. Polvo y rascaduras y destramar van tras los puntos sueltos; reducir
ruido trabaja en los canales.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Añadir ruido** | 3 | `effect.add_noise` |
| **Mediana** | 1 | `effect.median` |
| **Reducir ruido** | 4 | `effect.reduce_noise` |
| **Polvo y rascaduras** | 2 | `effect.dust_scratches` |
| **Destramar** | aplica directo | `effect.despeckle` |

## Pixelizar

Juntar píxeles en formas mayores: cuadrados, cristales, puntos, tramas de medio tono.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Pixelizar** | 1 | `effect.pixelate` |
| **Medio tono de color** | 4 | `effect.color_halftone` |
| **Cristalizar** | 1 | `effect.crystallize` |
| **Faceta** | aplica directo | `effect.facet` |
| **Fragmento** | aplica directo | `effect.fragment` |
| **Mezzotinta** | 1 | `effect.mezzotint` |
| **Puntillismo** | 1 + colores | `effect.pointillize` |

## Estilizar

Efectos que dejan atrás la fotografía: bordes, relieve, pintura al óleo, viñeta, viento.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Hallar bordes** | aplica directo | `effect.find_edges` |
| **Relieve** | 3 | `effect.emboss` |
| **Resplandor difuso** | 3 | `effect.glow` |
| **Pintura al óleo** | 1 | `effect.oil_paint` |
| **Solarizar** | aplica directo | `effect.solarize` |
| **Viñeta** | 3 | `effect.vignette` |
| **Difusión** | 1 | `effect.diffuse` |
| **Extrusión** | 5 | `effect.extrude` |
| **Azulejos** | 3 + colores | `effect.tiles` |
| **Trazar contorno** | 2 | `effect.trace_contour` |
| **Viento** | 2 | `effect.wind` |

## Distorsionar

Los píxeles quedan, la geometría se mueve: remolinos, ondas, coordenadas polares, una esfera.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Molinete** | 1 | `effect.twirl` |
| **Encoger** | 1 | `effect.pinch` |
| **Onda** | 3 | `effect.wave` |
| **Coordenadas polares** | 1 | `effect.polar_coordinates` |
| **Rizo** | 2 | `effect.ripple` |
| **Distorsionar** | 2 | `effect.shear` |
| **Esferizar** | 2 | `effect.spherize` |
| **Zigzag** | 3 | `effect.zigzag` |

## Renderizar

Estos dibujan en vez de cambiar: nubes, fibras, un reflejo de lente, iluminación con sus nueve
ajustes.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Nubes** | 3 + colores | `effect.clouds` |
| **Nubes de diferencia** | 3 + colores | `effect.difference_clouds` |
| **Fibras** | 2 + colores | `effect.fibers` |
| **Destello de lente** | 4 | `effect.lens_flare` |
| **Efectos de iluminación** | 9 | `effect.lighting` |

## Otros

La caja de herramientas de la caja de herramientas: paso alto, desplazamiento, mínimo y máximo,
y una convolución personalizada que usted escribe en un núcleo 5×5.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Paso alto** | 1 | `effect.high_pass` |
| **Desplazamiento** | 3 | `effect.offset` |
| **Mínimo** | 1 | `effect.minimum` |
| **Máximo** | 1 | `effect.maximum` |
| **HSB/HSL** | 1 | `effect.hsb_hsl` |
| **Personalizado** | 27 | `effect.custom` |

## Vídeo

Dos viejos conocidos del material entrelazado.

| Efecto | Ajustes | Comando |
| --- | --- | --- |
| **Colores NTSC** | aplica directo | `effect.ntsc_colors` |
| **Desentrelazar** | 2 | `effect.deinterlace` |

Los estilos de capa, los degradados, el texto y la herramienta licuar no están en esta lista:
son diálogos propios, y la [guía de uso](user-guide.md) pasa por ellos.
