---
description: >-
  Capas en OpenPix Studio: píxeles, grupos, capas de ajuste y de relleno, máscaras y máscaras de
  recorte, estilos, formas, objetos inteligentes y las reglas que el motor aplica.
---

# Capas y máscaras

Un documento es una pila. Cada capa en ella es de uno de cuatro tipos — **píxeles**, **grupo**,
**ajuste** o **relleno** — y lo que parece ser más tipos, como texto, forma u objeto
inteligente, son capas de píxeles que guardaron el origen del que salieron.

## Lo que toda capa tiene

| Propiedad | Qué es |
| --- | --- |
| Nombre | Hasta 64 caracteres |
| Visible | Una capa oculta sale entera de la composición |
| Bloqueada | Rechaza pintura, filtros, ajustes y movimiento |
| Opacidad | De 0 a 1 |
| Modo de fusión | Uno entre 27 |

Los modos son Normal y Disolver; Oscurecer, Multiplicar, Subexponer color, Subexposición
lineal y Color más oscuro; Aclarar, Trama, Sobreexponer color, Sobreexposición lineal y Color
más claro; Superponer, Luz suave, Luz fuerte, Luz intensa, Luz lineal, Luz focal y Mezcla
definida; Diferencia, Exclusión, Restar y Dividir; y Tono, Saturación, Color y Luminosidad.

```sh
openpixstudio-cli run foto.opx --cmd layer.set index=1 opacity=0.6 blend=multiply
```

!!! note "Los modos van por id, no por el nombre en pantalla"

    `layer.set blend=` acepta el id del propio motor — `multiply`, `soft-light`, `color-burn`,
    con guion —, que es también lo que graba el archivo de proyecto, así que significa lo mismo
    en cualquier idioma de la interfaz. El nombre que muestra el panel no es un valor:
    `blend=Multiply` se rechaza, y el error lista los ids. `describe layer.set` lista los 27, y
    el mismo conjunto sirve a `edit.fill`, `edit.stroke` y los dos modos de `layer.style`.

    Fíjese en el guion — `soft-light`, nunca `soft_light` — porque el modo de fusión es uno de
    los pocos ids grabados **como texto** dentro del archivo de proyecto, así que la grafía es
    la del formato y no puede cambiar sin romper archivos ya guardados. El id de estilo de capa
    nunca llega al archivo (los estilos van como números), y por eso conserva el guion bajo que
    usa el resto de los comandos: `drop_shadow`, `color_overlay`.

## Grupos

Un grupo contiene capas y es él mismo una capa: tiene opacidad, modo de fusión y máscara
propios, y ocultarlo oculta todo lo que hay dentro. Los grupos anidan **hasta 64 niveles**.

| Comando | Qué hace |
| --- | --- |
| `layer.group` | Pone la capa en un grupo nuevo |
| `layer.ungroup` | Deshace el grupo, conservando las capas |
| `layer.move_into_group` | Mueve una capa al grupo que usted indique |
| `layer.move_out_of_group` | La saca de vuelta, encima del grupo |

Un grupo compone como una unidad, y eso es lo que hace que su opacidad signifique algo distinto
de la opacidad de cada capa que hay dentro.

## Máscaras

La máscara esconde parte de la capa sin borrar nada: el negro esconde, el blanco muestra, y los
grises intermedios son parciales. Un solo comando cubre la vida entera de una máscara.

| Operación | Qué hace |
| --- | --- |
| `add` | Da una máscara a la capa — `reveal_all`, `hide_all` o `from_selection` |
| `remove` | Tira la máscara, sin tocar los píxeles |
| `apply` | Hornea la máscara en los píxeles y luego la quita |
| `invert` | Cambia lo escondido por lo mostrado |
| `enable`, `disable` | Apaga la máscara sin perderla |
| `fill` | La rellena con un valor de 0 a 255 |
| `to_selection` | Carga la máscara de vuelta como selección |

```sh
openpixstudio-cli run foto.opx --cmd layer.mask operation=add mode=from_selection
```

## Máscaras de recorte

La capa recortada solo aparece donde la capa de abajo tiene píxeles. Es la manera de pintar o
ajustar dentro de una forma sin tocarla.

Las reglas merecen leerse, porque deciden lo que usted recibe:

- La base es la **hermana más cercana por debajo** — en el mismo grupo — que no esté ella misma
  recortada. Varias recortadas seguidas comparten una base.
- Un grupo, una capa de píxeles o una de relleno pueden ser base. **Una capa de ajuste no**:
  las recortadas sobre una de ellas se comportan como capas corrientes.
- Las recortadas **heredan la opacidad y el modo de la base**, y ocultar la base esconde el
  conjunto.
- Sin hermana debajo, la capa aparece sin recorte y el comando se rechaza.

Fusionar una recortada sobre su propia base aplica el recorte. Fusionar una capa corriente
sobre una recortada se rechaza, porque la imagen cambiaría.

## Capas de ajuste

La capa de ajuste aplica una corrección a todo lo que está debajo, y sigue siendo editable. Son
24: brillo y contraste, niveles, curvas, exposición, vibración, tono y saturación, equilibrio
de color, blanco y negro, filtro de fotos, temperatura, mezclador de canales, color selectivo,
invertir, posterizar, umbral, mapa de degradado, desaturar, reemplazar color, sombras e
iluminaciones, tonalización HDR, ecualizar, y las tres automáticas — tonos, contraste y color.

```sh
openpixstudio-cli run foto.opx --cmd layer.new_adjustment effect=curves
```

Recórtela para limitarla a una capa, o pinte su máscara para limitarla a una región.

## Capas de relleno

La capa de relleno es un color sólido, un degradado o un motivo, guardada como especificación en
vez de píxeles que hay que rehacer. Si hay una selección cuando la crea, la selección pasa a ser
su máscara.

El degradado tiene cinco formas — lineal, radial, angular, reflejado y rombo —, ángulo (0° de
izquierda a derecha, 90° de abajo arriba), escala del 10% al 1000%, hasta 16 paradas de color y
un interruptor para invertir.

`layer.new_fill` acepta `gradient=linear|radial|angular|reflected|diamond` — ids otra vez, y
los mismos en cualquier idioma: reflejado es `reflected` y rombo es `diamond`.

La capa de relleno tiene siempre el tamaño del lienzo. Para la composición, las miniaturas y las
fusiones cuenta como capa de píxeles, pero pintar, los efectos, mover y transformar la rechazan
— `layer.rasterize` la convierte en capa corriente, con los píxeles que tiene ahora.

## Estilos de capa

Nueve efectos se prenden a una capa y cambian cuando usted quiera: sombra paralela, sombra
interior, resplandor exterior, resplandor interior, bisel, satinado, superposición de color,
superposición de degradado y trazo. Cada uno tiene modo de fusión, opacidad, color, ángulo,
distancia, extensión y tamaño propios, y el par de controles **fusionar si** decide qué tonos de
la capa y de lo que hay debajo participan.

`layer.style_clear` los quita. `layer.style_bake` los graba en una copia de los píxeles, que es
lo que exportar a un formato aplanado hace de todos modos — y deja intacto el documento abierto.

## Formas, trazados y texto

`layer.shape` hace un rectángulo, una elipse, un polígono (de 3 a 100 lados, con ajuste de
estrella), una línea o un trazado libre. `layer.path` lee de vuelta los anclajes y los
manejadores en coordenadas del documento, y `layer.set_path` los sustituye en un solo paso del
historial. `layer.text` escribe una capa de texto con familia, cuerpo, peso, color y alineación.

Todas siguen siendo editables hasta que las rasterice.

## Objetos inteligentes

`layer.to_smart` envuelve una capa para que escalar y girar vuelvan siempre al original, en vez
de degradar lo que está en pantalla. `smart.replace` cambia el contenido por otro archivo,
manteniendo la transformación; `smart.export` graba el original de vuelta.

## Varias capas a la vez

`layer.pick` elige un conjunto de capas por índice y dice cuál es la activa. Con un conjunto
elegido:

| Comando | Qué hace |
| --- | --- |
| `layer.link`, `layer.unlink` | Hace que se muevan juntas, o lo detiene |
| `layer.align_picked` | Izquierda, centro horizontal, derecha, arriba, centro vertical, abajo |
| `layer.distribute` | Las espacia por igual a lo largo de una de esas seis |
| `layer.delete_picked` | Las borra todas en un solo paso del historial |

`layer.align` hace lo mismo para una capa contra la selección, o contra el documento cuando no
hay ninguna.

## Mover y transformar

`layer.transform` escala de 0,001× a 100×, gira hasta una vuelta entera hacia cualquier lado y
desplaza hasta 80000 px. `layer.transform_quad` recibe las cuatro esquinas, que es como se
consigue una distorsión o una perspectiva. `layer.liquify` empuja los píxeles con un pincel —
empujar, reconstruir, girar hacia los dos lados, fruncir o inflar.

Mientras la transformación sigue viva, el motor continúa leyendo la capa como era y solo graba
píxeles cuando usted confirma — así que mover los manejadores una docena de veces no le cuesta
nada a la imagen. Una vez confirmada, los píxeles son los píxeles: es el objeto inteligente de
arriba el que guarda el original para la próxima vez.
