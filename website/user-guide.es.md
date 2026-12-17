---
description: >-
  Cómo usar OpenPix Studio: el área de trabajo, las herramientas, capas, grupos y máscaras, selecciones, ajustes y filtros, transformación, texto e historial.
---

# Guía de uso

OpenPix Studio abre una foto, un PSD con capas o un lienzo en blanco, y guarda lo que usted
hace como capas, máscaras y pasos de historial que puede recorrer hacia atrás. Esta página
repasa la ventana, las herramientas y las operaciones, y termina con algunas tareas completas.

<figure class="op-figure" markdown>
<img class="op-figure__dark" src="../img/app-dark.png" width="1200" height="750" alt="El espacio de trabajo de OpenPix Studio: herramientas a la izquierda, opciones de la herramienta bajo la barra de título, el documento en el centro y el panel Studio a la derecha." loading="lazy">
<img class="op-figure__light" src="../img/app-light.png" width="1200" height="750" alt="El espacio de trabajo de OpenPix Studio: herramientas a la izquierda, opciones de la herramienta bajo la barra de título, el documento en el centro y el panel Studio a la derecha." loading="lazy">
<figcaption>El mismo espacio de trabajo en los temas Tinta y Papel. El documento siempre queda sobre la superficie más oscura del tema, para que la imagen se lea antes que la interfaz.</figcaption>
</figure>

## Primeros pasos

1. **Abra algo.** *Archivo → Abrir imagen* lee PNG, JPEG, TIFF, PSD y el resto de los
   [formatos admitidos](formats.md); *Archivo → Nuevo* empieza un lienzo en blanco. Cada
   archivo recibe su pestaña, y un PSD llega con sus capas intactas.
2. **Conserve el original.** Duplique la capa antes de pintar sobre ella. La copia es lo que
   usted edita; la capa de abajo es la comparación, y adonde vuelve.
3. **Cambie algo.** Elija una herramienta en la caja (o pulse su letra), configúrela en la
   franja de opciones bajo la barra de título, y trabaje en el lienzo. Los ajustes y los
   filtros están en sus propios menús y muestran la vista previa antes de confirmar.
4. **Vuelva cuando lo necesite.** Cada gesto confirmado es un paso de historial. El panel de
   historial avanza y retrocede por ellos, y una operación que no pasa la validación deja el
   documento exactamente como estaba.
5. **Guarde, o exporte.** *Guardar proyecto* escribe un `.opx` que conserva las capas, las
   máscaras y los ajustes, para que pueda reabrir el trabajo. *Exportar* escribe la imagen
   terminada — PNG, JPEG, TIFF o un PSD con capas — sin cambiar adónde apunta el proyecto.

## El espacio de trabajo

La ventana tiene **barra de título integrada** en Windows y Linux (macOS conserva el marco y
la barra de menús nativos), la **caja de herramientas** a la izquierda, la franja de
**opciones de la herramienta** bajo la barra de título, **documentos en pestañas** en el
centro y el panel **Estudio** a la derecha, con colores, capas, canales, historial y
navegador.

Los paneles se pueden redimensionar o dejar flotando, y el tema y la disposición se guardan
entre sesiones. Los dos temas — **Tinta** y **Papel** — usan el mismo esquema de colores,
invertido.

## Herramientas

Pulse una letra para elegir la herramienta y púlsela de nuevo para alternar dentro del grupo:

| Tecla | Grupo |
| --- | --- |
| `V` | Mover |
| `M` | Selección rectangular y elíptica |
| `L` | Lazo, lazo poligonal, lazo magnético |
| `W` | Selección rápida, varita mágica |
| `C` | Recortar |
| `I` | Cuentagotas |
| `B` | Pincel, lápiz, sustitución de color |
| `E` | Borrador, borrador de fondos, borrador mágico |
| `G` | Bote de pintura, degradado |
| `S` | Tampón de clonar, tampón de motivo |
| `P` | Pluma, selección directa |
| `T` | Texto |
| `U` | Formas: rectángulo, elipse, línea y polígono |
| `H` | Mano |
| `Z` | Zoom |

La retoque (pincel corrector puntual, pincel corrector, parche, ojos rojos), el pincel de
historia, desenfoque/enfoque/dedo y sobreexponer/subexponer/esponja están en sus propios
grupos de la caja de herramientas.

Otras teclas: **Espacio** desplaza la vista, **X** intercambia los colores frontal y de fondo,
**D** restaura los colores por defecto y **Ctrl+Shift+P** abre la paleta de comandos.

## Capas, grupos y máscaras

Las capas tienen opacidad, uno de los 27 modos de fusión, visibilidad y bloqueo, y se pueden
duplicar, reordenar, combinar y desplazar. Se pueden agrupar, desagrupar y mover entre grupos,
hasta 64 niveles.

Las **capas de ajuste** son no destructivas: guardan sus parámetros, admiten una máscara y se
evalúan al componer el documento, así que puede reabrirlas y cambiarlas cuando quiera.

Las máscaras vienen en varias formas: una **máscara de capa** (descubrir todo, ocultar todo o
a partir de la selección — luego invertida, rellenada, activada, desactivada, cargada como
selección, aplicada o eliminada), una **máscara de recorte** que confina la capa a la de
abajo, y la **máscara rápida** para pintar una selección.

## Selecciones

Rectángulo, elipse, lazo, lazo poligonal, lazo magnético, selección rápida y varita mágica,
todas con los operadores de combinación (nueva, añadir, restar, intersecar). **Selección →
Modificar** añade desvanecer, expandir, contraer y borde. Una selección se puede guardar en un
canal alfa y volver a cargarse, y se puede transformar sola, sin tocar los píxeles.

## Ajustes y filtros

Son 81 — 24 ajustes y 57 filtros — cada uno con vista previa en vivo: curvas, niveles por
canal, exposición, intensidad, equilibrio de color, blanco y negro, filtro de fotografía,
temperatura, mapa de degradado, tono y contraste automáticos, desenfoque de movimiento,
mediana, paso alto, resplandor difuso, pintura al óleo, viñeta, remolino, encoger, ondas,
nubes, mínimo/máximo y las familias de desenfoque, ruido, pixelizar, distorsionar,
interpretar, estilizar y vídeo.

## Transformar y texto

**Ctrl+T** transforma la capa activa: escala, proporciones vinculadas, rotación libre,
desplazamiento, sesgar, distorsionar y perspectiva. Se conservan la transparencia y los
píxeles fuera del lienzo, y confirmar el gesto registra una edición reversible.

El **texto** (`T`) sigue siendo editable: la capa guarda la cadena, la fuente instalada, el
tamaño, negrita/cursiva, el color y la alineación, y puede reabrirse después. Para pintar
encima, use Capa → Rasterizar.

Los **objetos inteligentes** conservan su origen: transfórmelos cuantas veces quiera sin
acumular pérdida, sustituya el contenido o exporte el original.

## Historial, acciones y lotes

Cada gesto confirmado se convierte en un estado del historial, y un fallo validado deja el
documento intacto. El panel de historial recorre esos estados hacia atrás y hacia adelante.

Las **acciones** graban una secuencia de operaciones — ajustes, filtros y cambios de tamaño
confirmados en un diálogo — que luego puede editar como JSON (el mismo formato que usan los
guiones de la línea de comandos) y repetir en otro documento, o sobre una carpeta entera con
**Lotes**.

## Tareas comunes

### Separar un objeto del fondo

1. Tome la selección rápida o la varita mágica (`W`) y pase sobre el objeto. Los operadores de
   combinación, en la franja de opciones, suman a la selección o restan de ella donde se pasó.
2. *Selección → Refinar selección* trabaja el borde: desvanecer, expandir o contraer, para que
   el recorte no parezca un recorte.
3. Convierta la selección en **máscara de capa**, en vez de borrar. Los píxeles siguen donde
   están, ocultos por la máscara, y pintar de blanco o negro en la máscara los devuelve u
   oculta más — en cualquier momento, incluso mañana.

### Corregir color sin destruir

1. Añada una **capa de ajuste** — curvas, niveles, tono y saturación, equilibrio de color — en
   vez de aplicar el ajuste a los píxeles.
2. Conserva sus parámetros. *Capa → Editar capa de ajuste* reabre el mismo diálogo con los
   valores que usted puso, cuantos pasos después sea.
3. Pinte en su máscara para decidir dónde se aplica, y use *Capa → Crear máscara de recorte*
   para confinarla a la capa de abajo, en vez de toda la pila.

### Entregar el archivo a otra persona

- Guarde su copia en `.opx`: es el único formato que lleva todo lo que el proyecto sabe,
  incluidos los ajustes del historial.
- Quien necesita las capas recibe un **PSD**: *Exportar* escribe versión 1, RGB, 8 bits, con un
  compuesto que los demás programas leen. Texto, rellenos y formas salen como píxeles — el
  archivo no lleva el origen editable.
- Quien necesita una imagen recibe **PNG** (bordes nítidos, transparencia) o **JPEG** (fotos).

!!! note "Exportar no es guardar"

    El proyecto sigue apuntando al `.opx`, así que el próximo *Guardar* no sobrescribe lo que
    usted exportó, y el documento no pasa a apuntar al `.psd`.

### Repetir la misma edición en una carpeta

1. *Archivo → Automatizar → Acciones* graba una secuencia de operaciones — ajustes, filtros,
   cambios de tamaño confirmados en un diálogo.
2. La grabación es JSON, y puede editarla a mano. Es el mismo formato que lee la línea de
   comandos.
3. El **lote** la repite en una carpeta desde la ventana; `openpixstudio-cli batch` hace lo
   mismo sin abrir ninguna. Vea la [línea de comandos](cli.md).

## Dónde se guardan las preferencias

Los temas, la disposición, las muestras y las preferencias se guardan por usuario en el propio
almacén de ajustes de Qt. Las compilaciones, el entorno de Python, los paquetes y las capturas
se escriben fuera del árbol de fuentes, en el área de caché de cada sistema.
