# OpenPix Studio

OpenPix Studio es un editor de imágenes de escritorio. El procesamiento de píxeles vive en un
**motor C11** y la interfaz es **Qt 6 (PySide6)**. El espacio de trabajo reúne herramientas,
opciones contextuales, documentos en pestañas, colores, capas e historial, en los temas
**grafito** y **blanco** — el mismo esquema de colores, invertido.

![Ventana de OpenPix Studio: barra de título integrada, caja de herramientas, lienzo con cuadros de
transparencia y panel Estudio](img/app-dark.png#only-dark)
![Ventana de OpenPix Studio: barra de título integrada, caja de herramientas, lienzo con cuadros de
transparencia y panel Estudio](img/app-light.png#only-light)

En el código el nombre es `openpixstudio` (biblioteca `openpixstudio_native`, objetivos de CMake,
variables `OPENPIXSTUDIO_*`) y los proyectos usan la extensión `.opx`. Los proyectos `.phx`
antiguos siguen abriéndose y se guardan como `.opx`.

## Qué hace

- **Capas ráster** — opacidad, 27 modos de fusión, visibilidad, bloqueo, duplicación,
  ordenación, combinación y desplazamiento.
- **Grupos y capas de ajuste** — agrupar, desagrupar y mover capas entre grupos; ajustes no
  destructivos con máscara, reeditables, evaluados en la composición.
- **Selecciones** — rectángulo, elipse, lazo, varita mágica y los operadores de combinación,
  además de **Selección → Modificar** con desvanecer, expandir, contraer y borde.
- **Pintura** — pincel, lápiz, borrador, bote de pintura, degradado y cuentagotas.
- **Tampón de clonar** — `Alt`+clic define el origen; al pintar se copia de la capa activa, con
  alineación, selección, opacidad y un estado de historial por trazo.
- **Transformar** (`Ctrl+T`) — escala, proporciones vinculadas, rotación libre y
  desplazamiento, además de sesgar, distorsionar y perspectiva. Conserva la transparencia y
  los píxeles fuera del lienzo; confirmar registra una edición reversible.
- **Texto reeditable** (`T`) — fuente instalada, tamaño, negrita/cursiva, color y alineación.
  La capa guarda el texto y puede reabrirse.
- **Objetos inteligentes** — convertir, transformar sin pérdida acumulada, sustituir el
  contenido y exportar el origen.
- **Máscaras** — máscara de capa (descubrir todo, ocultar todo o a partir de la selección;
  invertir, rellenar, activar/desactivar, cargar como selección, aplicar y eliminar), máscara
  de recorte, máscara rápida y pintura sobre la máscara.
- **81 ajustes y filtros** (24 ajustes y 57 filtros) con vista previa en vivo.
- **Capas de relleno**, **guías** con ajuste magnético, **canales alfa** y transformar la
  selección.
- **Archivos** — proyectos `.opx` escritos de forma atómica; importa y exporta una larga lista
  de [formatos](formats.md).
- **Acciones y lotes** — grabar una secuencia de operaciones y repetirla sobre varios archivos.
- **Línea de comandos** — editar y exportar sin ventana, o dirigir la ventana abierta
  ([línea de comandos](cli.md)).

## Todavía no incluye

Texto de párrafo, formas personalizadas y operaciones booleanas de vectores, ajustes y texto
editables importados de PSD, ni 16 bits por canal durante la edición. El tampón de clonar
muestrea solo la capa activa. Los grupos y ajustes componen por región con halo; los efectos
no locales todavía recomponen la capa entera en cada paso.

## Por dónde empezar

- [Instalación](install.md) — paquetes, el asistente y compilar desde las fuentes.
- [Guía de uso](user-guide.md) — el espacio de trabajo, las herramientas y los paneles.
- [Línea de comandos](cli.md) — automatización, lotes y agentes de IA.
- [Contribuir](contributing.md) — organización del repositorio, fronteras y pruebas.
