# Herramientas

La caja de herramientas baja por el lado izquierdo de la ventana. Pulse una letra para elegir
una herramienta, y púlsela de nuevo para recorrer las que comparten esa letra; lo que tenga en
la mano se configura en la barra de opciones, bajo la barra de título.

## Seleccionar y mover

Lo seleccionado es lo que alcanza la siguiente operación. La selección sobrevive al cambio de
herramienta, y Ctrl+D la deshace.

| Tecla | Herramienta | Qué hace |
| --- | --- | --- |
| `V` | **Mover** | Arrastre para mover la capa activa. Flechas: 1 px (Shift: 10 px). |
| `M` | **Marco rectangular** | Shift: añadir | Alt: restar | Shift+Alt: intersección |
| `M` | **Marco elíptico** | Shift: añadir | Alt: restar | Shift+Alt: intersección |
| `L` | **Lazo** | Dibuje el contorno con el ratón; al soltar, la forma se cierra. |
| `L` | **Lazo poligonal** | Clic crea vértices. Enter o doble clic cierra; Esc cancela; Retroceso vuelve uno. |
| `L` | **Lazo magnético** | Haga clic y contornee: el lazo sigue los bordes. Enter cierra; Esc cancela; Retroceso vuelve. |
| `W` | **Selección rápida** | Pinte sobre el área: la selección crece hasta los bordes. Alt resta. |
| `W` | **Varita mágica** | Haga clic para seleccionar los colores parecidos. |
| `C` | **Recorte** | Arrastre el área que desea conservar. Enter aplica, Esc cancela. |

## Pintar y rellenar

Estas trabajan en la capa activa, dentro de la selección cuando la hay. La barra de opciones
define la punta, la opacidad y la mezcla.

| Tecla | Herramienta | Qué hace |
| --- | --- | --- |
| `B` | **Pincel** | Shift+clic: recta desde el último punto. [ y ] cambian el tamaño. |
| `B` | **Lápiz** | Punta sin suavizado, ideal para pixel art. |
| `B` | **Sustitución de color** | Cambia el tono y la saturación de los colores parecidos por el color frontal. |
| `E` | **Borrador** | Borra a transparente. [ y ] cambian el tamaño. |
| `E` | **Borrador de fondos** | Borra solo los colores parecidos al del centro de la punta. |
| `E` | **Borrador mágico** | Haga clic para borrar los colores parecidos al que marcó. |
| `G` | **Bote de pintura** | Haga clic para rellenar el área parecida con el color frontal. |
| `G` | **Degradado** | Arrastre del inicio al final del degradado. |

## Retocar

Todas leen píxeles de un lugar y los escriben en otro, así que todas quieren un origen: un
punto muestreado, una selección o un estado del historial.

| Tecla | Herramienta | Qué hace |
| --- | --- | --- |
| `J` | **Pincel corrector puntual** | Pinte sobre la imperfección; al soltar, desaparece con la textura de alrededor. |
| `J` | **Pincel corrector** | Alt+clic define el origen; la muestra asume los tonos del área. |
| `J` | **Parche** | Seleccione el área a corregir y arrastre la selección hasta una buena. |
| `J` | **Ojos rojos** | Haga clic en el ojo o arrastre un rectángulo a su alrededor. |
| `S` | **Tampón de clonar** | Alt+clic define el origen; arrastre para clonar en la capa activa. |
| `S` | **Tampón de motivo** | Pinta con el motivo elegido (Edición › Definir motivo). |
| `Y` | **Pincel de historia** | Pinta con los píxeles del estado de origen marcado en el panel Historial. |

## Enfoque y tono

Pinceles que cambian lo que ya está ahí en vez de depositar color. Use una intensidad baja y
construya el efecto por pasadas.

| Tecla | Herramienta | Qué hace |
| --- | --- | --- |
| `R` | **Desenfocar** | Suaviza por donde pasa; pasar de nuevo desenfoca más. |
| `R` | **Enfocar** | Realza el detalle por donde pasa; use poca intensidad. |
| `R` | **Dedo** | Arrastra el color como un dedo en pintura fresca. |
| `O` | **Sobreexponer** | Aclara por donde pasa. Rango y exposición en la barra de opciones. |
| `O` | **Subexponer** | Oscurece por donde pasa. Rango y exposición en la barra de opciones. |
| `O` | **Esponja** | Satura o desatura por donde pasa. |

## Formas y trazados

Las formas salen en el color frontal, en la capa activa. La pluma dibuja un trazado, y la
selección directa lo remodela después.

| Tecla | Herramienta | Qué hace |
| --- | --- | --- |
| `U` | **Rectángulo** | Shift: cuadrado | Alt: desde el centro |
| `U` | **Elipse** | Shift: círculo | Alt: desde el centro |
| `U` | **Línea** | Shift: ángulos de 45° | anchura en la barra de opciones |
| `U` | **Polígono** | Arrastre del centro hacia fuera | Shift: ángulos de 15° | lados y estrella en la barra |
| `P` | **Pluma** | Clic: esquina | arrastre: curva | Enter o clic en el 1.º punto cierra | Esc cancela |
| `A` | **Selección directa** | Arrastre puntos y manejadores de la forma | Alt: manejadores sueltos | Supr borra el punto |

## Mirar de cerca

Ninguna de ellas cambia un píxel: cambian hacia dónde mira, o qué color tiene en la mano.

| Tecla | Herramienta | Qué hace |
| --- | --- | --- |
| `I` | **Cuentagotas** | Clic: color frontal | Alt+clic: color de fondo. |
| `H` | **Mano** | Arrastre para mover la vista. Atajo temporal: mantenga Espacio. |
| `Z` | **Zoom** | Clic acerca | Alt+clic aleja | rueda del ratón en cualquier herramienta. |

## Teclas que no son herramientas

**Espacio** mueve la vista mientras lo mantiene, **X** intercambia el color frontal y el de
fondo, **D** devuelve el negro y el blanco predeterminados, **T** inicia una caja de texto y
**Ctrl+Shift+P** abre la paleta de comandos. La lista completa está en la página de [atajos de
teclado](shortcuts.md).

Cada una de ellas también es un comando, así que el mismo trabajo se hace sin la ventana: vea
la [línea de comandos](cli.md).
