---
description: >-
  Formatos que OpenPix Studio lee y escribe: sus proyectos .opx, PSD y PSB con capas, PNG, JPEG, TIFF, HDR y DPX, con gestión de color en sRGB.
---

# Formatos de archivo

## Proyectos

Los proyectos de OpenPix Studio usan la extensión `.opx` y se escriben de forma **atómica**: un
fallo al guardar nunca destruye el archivo anterior. El formato tiene versiones — la 2 añadió
máscaras y texto, la 3 grupos y ajustes, la 4 recorte, capas de relleno, guías y canales, la 5
bibliotecas y degradados, la 6 ajustes con más de ocho parámetros, la 7 estilos de capa, la 8
trazados de forma y la 9 objetos inteligentes.

Los proyectos `.phx` antiguos siguen abriéndose y se guardan como `.opx`.

## Importar

PNG, JPEG, BMP, TGA, GIF, HDR, TIFF, PCX, WBMP, PNM/PAM/PFM, Pixar, Cineon/DPX y PSD/PSB.

PSD y PSB entran **con sus capas**: posición, nombre, opacidad, visibilidad, modo de fusión
(27 claves), recorte, bloqueo, máscaras de capa, grupos de hasta 64 niveles, capas de color
sólido, máscaras vectoriales y canales alfa con nombre. Se aceptan RGB y escala de grises a 8
o 16 bits por canal (16 se reduce a 8), comprimidos en RAW, RLE, ZIP o ZIP con predicción
horizontal.

El archivo se rechaza con un mensaje, en lugar de abrirse a medias, cuando la firma o la
versión no son válidas, cuando el modo es CMYK, Lab, indexado, mapa de bits, duotono o
multicanal, a 1 o 32 bits, o cuando un lado supera los 20000 px. Las capas de ajuste, los
rellenos de degradado y de motivo sin píxeles y las máscaras de grupo se cuentan en el informe
y quedan fuera.

Un **perfil ICC** encontrado en el archivo se convierte a sRGB al abrir, y la barra de estado
lo indica.

## Exportar

PNG, JPEG, BMP, TGA, TIFF, PSD con capas, PCX, WBMP, PNM/PAM/PFM, HDR, Pixar, Cineon y DPX.

Exportar a PSD escribe la versión 1, RGB, 8 bits, con las capas en RLE y una composición que
las demás aplicaciones pueden leer. El texto, los rellenos y las formas se escriben como
píxeles — el archivo no lleva el origen editable. Los estilos de capa se integran en una copia
de los píxeles, lo que deja intacto el documento abierto. Las capas de ajuste quedan fuera, ya
que la composición ya muestra su efecto.

Guardar en PSD es **exportar**: el proyecto `.opx` sigue siendo el formato completo y el
documento no pasa a apuntar al `.psd`.

## Color

Los píxeles son RGBA8 con alfa no premultiplicado, y el espacio de trabajo es sRGB. Editar a
16 bits por canal todavía no existe — los archivos de 16 bits se leen y se reducen a 8.
