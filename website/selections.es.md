---
description: >-
  Selección en OpenPix Studio: la selección es una máscara de 8 bits, así que el borde puede
  estar medio seleccionado. Los marcos, el lazo, la varita, gama de colores, modificar y perfilar.
---

# Selección

Aquí la selección no es un contorno. Es una **máscara de 8 bits del tamaño del documento**: 0 es
fuera, 255 es dentro, y todo lo intermedio está parcialmente seleccionado. Ese único hecho
explica casi todo lo que viene después.

Toda edición de píxeles — pintar, rellenar, un degradado, un ajuste, un filtro, borrar, recortar
— se pondera por esa máscara:

```text
resultado = original + (editado − original) × m ÷ 255
```

Así que un borde difuminado no es un truco del dibujo; es una fila de píxeles que están de
verdad medio seleccionados, y toda herramienta lo respeta. Sin ninguna selección, la imagen
entera es editable, y una selección vacía en todas partes cuenta como sin selección.

## Combinar

Cada selección que usted hace puede sustituir a la anterior o combinarse con ella:

| Modo | Al empezar el gesto | Qué obtiene |
| --- | --- | --- |
| Nueva | — | `nueva` |
| Añadir | Shift | `max(actual, nueva)` |
| Restar | Alt | `min(actual, 255 − nueva)` |
| Intersección | Shift+Alt | `min(actual, nueva)` |

La barra de opciones tiene los mismos cuatro, y el modificador gana mientras usted arrastra.
Todo comando de selección acepta el mismo `mode=replace|add|subtract|intersect`.

## Dibujar una

| Herramienta | Gesto | Qué hace |
| --- | --- | --- |
| Marco rectangular | Arrastrar | Un rectángulo alineado a los píxeles |
| Marco elíptico | Arrastrar | La elipse inscrita en ese rectángulo, borde suavizado a 4×4 muestras por píxel |
| Lazo | Dibujar | Un polígono cerrado al soltar |
| Varita mágica | Clic | Los píxeles parecidos al que usted pulsó |

Un clic sin arrastrar, en modo Nueva, quita la selección.

```sh
openpixstudio-cli run foto.png --cmd select.ellipse x=100 y=80 width=400 height=300
```

## Elegir por color

La varita hace una sola pregunta a cada píxel: para **cada** uno de los canales R, G, B y A, ¿la
diferencia con el color que usted pulsó está dentro de la tolerancia? La tolerancia va de 0 a
255.

- **Contiguo** se queda solo con los píxeles unidos al que usted pulsó, por sus cuatro lados.
  Desactívelo y entra todo píxel parecido de la imagen.
- **Todas las capas** muestrea la composición en vez de la capa activa.

`select.grow` extiende lo que tiene a los colores parecidos vecinos; `select.similar` toma todos
los colores parecidos del documento de una vez.

**Gama de colores** trabaja sobre la imagen entera en vez de partir de un clic: muestree un
color, o pida las iluminaciones, los medios tonos o las sombras, y ajuste una tolerancia de 0 a
200 para decir hasta dónde llega la familia.

```sh
openpixstudio-cli run foto.png --cmd select.color_range kind=shadows fuzziness=60
```

## Cambiar lo que tiene

`select.modify` hace las cinco operaciones clásicas, cada una con un valor de hasta 500 px:

| Operación | Qué hace |
| --- | --- |
| `feather` | Suaviza el borde a lo largo de esa distancia |
| `expand`, `contract` | Aumenta o encoge la selección entera |
| `border` | Se queda con una franja a lo largo del borde y descarta el resto |
| `smooth` | Redondea las esquinas y descarta las motas |

`select.transform` recibe las cuatro esquinas de la selección, así que usted escala, gira o
inclina la selección sin tocar un píxel.

## Perfilar un borde

`select.refine` es la del pelo y la piel, donde un borde duro simplemente está mal. Mira la
imagen dentro de un radio de hasta 250 px para encontrar dónde está el borde de verdad, y luego
aplica suavizado, desvanecimiento, contraste y un desplazamiento del borde hacia dentro o hacia
fuera.

Lo que sale es elección suya: la selección otra vez, una **máscara de capa** en la capa activa, o
una **capa nueva** con el resultado ya recortado.

```sh
openpixstudio-cli run foto.opx --cmd select.refine radius=12 feather=2 output=layer_mask
```

Mandarlo a una máscara o a una capa nueva gasta la selección: después no hay nada seleccionado, y
los comandos que necesitan una selección lo dicen en vez de hacer algo sorprendente.

## Guardar una selección

La selección es una máscara, así que se graba como una. `select.save_mask` la escribe como PNG, y
`select.load_mask` la lee de vuelta — por los grises del archivo o por su alfa, invertida si lo
pide, combinando con lo que ya está seleccionado.

Dentro de un documento, el cruce vale en los dos sentidos: `layer.mask operation=add
mode=from_selection` convierte la selección en máscara de capa, y `layer.mask
operation=to_selection` convierte una máscara de capa de vuelta en selección. Los canales alfa
guardan por nombre las que usted quiere conservar.

## Los comandos cortos

`select.all`, `select.none`, `select.invert` y `select.reselect` no tienen ningún ajuste.
`select.reselect` trae de vuelta la última selección que usted soltó, que es la que salva una
tarde.
