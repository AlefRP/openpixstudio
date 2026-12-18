---
description: >-
  Formatos que OpenPix Studio lee y graba: sus proyectos .opx, PSD y PSB con capas, PNG, JPEG,
  TIFF, HDR y DPX, paletas y tablas .cube, con gestión de color sRGB.
---

# Formatos de archivo

Dieciocho formatos abren y quince de ellos graban. La diferencia importa en un punto: el
proyecto es el único archivo que guarda todo — las capas, las máscaras, el texto que todavía se
edita — y todo lo demás es una imagen aplanada o un formato que deja algo por el camino.

## Qué abre, qué graba

| Formato | Extensión | Abre | Graba | |
| --- | --- | :-: | :-: | --- |
| Proyecto | `.opx` | ● | ● | Todo lo que tiene el documento |
| Photoshop | `.psd` | ● | ● | Abre con capas; graba aplanado en píxeles |
| Documento grande | `.psb` | ● | — | Abre con capas |
| PNG | `.png` | ● | ● | 8 o 16 bits, con alfa |
| JPEG | `.jpg`, `.jpeg` | ● | ● | La calidad es suya |
| TIFF | `.tif`, `.tiff` | ● | ● | 8 o 16 bits |
| GIF | `.gif` | ● | — | Primer fotograma |
| BMP | `.bmp` | ● | ● | |
| Targa | `.tga` | ● | ● | |
| PCX | `.pcx` | ● | ● | |
| Radiance HDR | `.hdr`, `.pic` | ● | ● | Alto rango dinámico |
| Pixar | `.pxr` | ● | ● | |
| Cineon | `.cin` | ● | ● | Escaneo de película |
| DPX | `.dpx` | ● | ● | Cine y vídeo |
| Netpbm | `.pbm`, `.pgm`, `.ppm`, `.pnm`, `.pam` | ● | ● | |
| Portable float | `.pfm` | ● | ● | Coma flotante |
| WBMP | `.wbmp` | ● | ● | Un bit |
| Proyectos antiguos | `.apx`, `.phx` | ● | — | Se graban de vuelta como `.opx` |

## Proyectos

Un proyecto se graba **atómicamente**: el archivo nuevo está completo antes de ocupar el lugar
del viejo, así que una caída o un disco lleno nunca cuestan la versión que usted tenía.

El formato está versionado, y cada versión trajo algo:

| Versión | Qué trajo |
| --- | --- |
| 1 | Capas de píxeles y la selección |
| 2 | Máscara por capa, y el origen de una capa de texto |
| 3 | Grupos y capas de ajuste |
| 4 | Máscaras de recorte, capas de relleno, guías y canales alfa |
| 5 | Degradados con varias paradas, y relleno de motivo |
| 6 | Capas de ajuste con más de ocho ajustes |
| 7 | Estilos de capa |
| 8 | Los trazados de las capas de forma |
| 9 | Objetos inteligentes, con sus esquinas y el original |

Al grabar se usa la **versión más antigua capaz de contener el documento**, para que un proyecto
simple siga abriendo en una versión anterior del programa. Los archivos escritos bajo los dos
nombres anteriores de este programa también abren, y se graban de vuelta como `.opx`.

## PSD y PSB

PSD y PSB entran **con las capas**: posición, nombre, opacidad, visibilidad, modo de fusión
(27 claves), recorte, bloqueo, máscaras de capa, grupos hasta 64 niveles, capas de color sólido,
máscaras vectoriales y canales alfa con nombre. RGB y escala de grises se aceptan a 8 o 16 bits
por canal (16 se reduce a 8), comprimidos como RAW, RLE, ZIP o ZIP con predicción horizontal.

Un archivo se rechaza con un mensaje, en vez de abrirse a medias, cuando la firma o la versión
no es válida, cuando el modo es CMYK, Lab, indexado, mapa de bits, duotono o multicanal, a 1 o
32 bits, o cuando un lado pasa de 20000 px. Las capas de ajuste, los rellenos de degradado y de
motivo sin píxeles, y las máscaras de grupo se cuentan en el informe y quedan fuera.

Exportar a PSD graba la versión 1, RGB, con las capas en RLE y una composición que los demás
programas leen — 8 bits por canal, o 16 cuando usted los pide. El texto, los rellenos y las
formas se graban como píxeles: el archivo no lleva el origen editable. Los estilos de capa se
hornean en una copia de los píxeles, lo que deja intacto el documento abierto. Las capas de
ajuste quedan fuera, ya que la composición muestra su efecto.

!!! note "Grabar en PSD es exportar"

    El proyecto `.opx` sigue siendo el formato completo, y el documento no pasa a apuntar al
    `.psd`. Si edita el PSD y graba de nuevo, está exportando de nuevo.

## Paletas y tablas de color

| Archivo | Extensión | Qué es |
| --- | --- | --- |
| Muestras | `.aco`, `.ase` | Paletas de colores, leídas y grabadas |
| Tabla de consulta | `.cube` | Una LUT 1D o 3D, aplicada como corrección |

Un archivo `.aco` lleva sus colores en el espacio en que fue escrito — RGB, HSB, CMYK, Lab o
escala de grises — y cada uno se convierte a la entrada. Un `.cube` lo carga el ajuste
**Consulta de colores**, así que una corrección hecha en otro sitio se aplica aquí.

## Color

Los píxeles son RGBA8 con alfa no premultiplicado, y el espacio de trabajo es sRGB. Un **perfil
ICC** encontrado en un archivo se convierte a sRGB cuando el documento abre, y la barra de
estado lo dice.

Editar a 16 bits por canal todavía no existe: un archivo de 16 bits se lee y se reduce a 8. La
profundidad que usted sí elige es la del archivo que graba — `--depth 16` en la
[línea de comandos](cli.md), para `.png`, `.tif` y `.psd`.
