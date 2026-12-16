---
description: >-
  Cómo usar OpenPix Studio: el área de trabajo, las herramientas, capas, grupos y máscaras, selecciones, ajustes y filtros, transformación, texto e historial.
---

# Guía de uso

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

## Dónde se guardan las preferencias

Los temas, la disposición, las muestras y las preferencias se guardan por usuario en el propio
almacén de ajustes de Qt. Las compilaciones, el entorno de Python, los paquetes y las capturas
se escriben fuera del árbol de fuentes, en el área de caché de cada sistema.
