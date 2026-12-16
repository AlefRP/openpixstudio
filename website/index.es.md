---
hide:
  - toc
description: >-
  Editor de imágenes libre y de código abierto para Windows, macOS y Linux: capas, máscaras, 81 ajustes y filtros, archivos PSD y línea de comandos.
seo_title: OpenPix Studio — editor de imágenes libre para Windows, macOS y Linux
---

<div class="op-hero" markdown>
<span class="op-hero__chip"><span class="op-hero__rgb" aria-hidden="true"><i></i><i></i><i></i></span>Editor de imágenes de escritorio, de código abierto</span>

# Cada píxel, <em>a la vista.</em>

<p class="op-hero__lead">Un editor de imágenes con su propio motor C11 e interfaz Qt 6: capas, máscaras, 81 ajustes y filtros, y una línea de comandos para todo lo demás.</p>

<div class="op-download" data-op-download>
<a class="md-button md-button--primary op-download__button" href="install/#windows" data-os="windows"><svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true"><path fill="currentColor" d="M1 2.5 7 1.7v5.8H1zM8 1.6 15 .7v6.8H8zM1 8.5h6v5.8l-6-.8zM8 8.5h7v6.8l-7-.9z"/></svg><span><strong>Descargar para Windows</strong><span class="op-download__file">Asistente · .exe</span></span></a>
<a class="md-button md-button--primary op-download__button" href="install/#macos" data-os="macos"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3z"/></svg><span><strong>Descargar para macOS</strong><span class="op-download__file">Imagen de disco · .dmg</span></span></a>
<a class="md-button md-button--primary op-download__button" href="install/#linux" data-os="linux"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m4 17 6-6-6-6"/><path d="M12 19h8"/></svg><span><strong>Descargar para Linux</strong><span class="op-download__file">Paquete · .tar.gz</span></span></a>
<a class="md-button op-download__guide" href="user-guide/">Leer la guía</a>
</div>

<p class="op-download__all">Disponible para Windows, macOS y Linux: <a href="#download">todas las descargas</a></p>

</div>

OpenPix Studio es un editor de imágenes de escritorio. El procesamiento de píxeles vive en un
**motor C11** y la interfaz es **Qt 6 (PySide6)**. El espacio de trabajo reúne herramientas,
opciones contextuales, documentos en pestañas, colores, capas e historial, en los temas
**Tinta** y **Papel** — el mismo esquema de colores, invertido.

![Ventana de OpenPix Studio: barra de título integrada, caja de herramientas, lienzo con cuadros de
transparencia y panel Estudio](img/app-dark.png#only-dark)
![Ventana de OpenPix Studio: barra de título integrada, caja de herramientas, lienzo con cuadros de
transparencia y panel Estudio](img/app-light.png#only-light)

En el código el nombre es `openpixstudio` (biblioteca `openpixstudio_native`, objetivos de CMake,
variables `OPENPIXSTUDIO_*`) y los proyectos usan la extensión `.opx`. Los proyectos `.phx`
antiguos siguen abriéndose y se guardan como `.opx`.

## Descargar OpenPix Studio { #download }

<p class="op-download__lead">La página elige su sistema. Todos los paquetes salen de las mismas fuentes.</p>

<div class="op-cards">
<a class="op-card" href="install/#windows" data-os="windows">
<span class="op-card__badge">Su sistema</span>
<span class="op-card__icon"><svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true"><path fill="currentColor" d="M1 2.5 7 1.7v5.8H1zM8 1.6 15 .7v6.8H8zM1 8.5h6v5.8l-6-.8zM8 8.5h7v6.8l-7-.9z"/></svg></span>
<span class="op-card__name">Windows</span>
<span class="op-card__text">Asistente de instalación, con acceso directo en Inicio y asociación de archivos.</span>
<span class="op-card__file">OpenPixStudio-Setup.exe</span>
</a>
<a class="op-card" href="install/#macos" data-os="macos">
<span class="op-card__badge">Su sistema</span>
<span class="op-card__icon"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3z"/></svg></span>
<span class="op-card__name">macOS</span>
<span class="op-card__text">OpenPixStudio.app dentro de una imagen de disco: arrástrela a Aplicaciones.</span>
<span class="op-card__file">OpenPixStudio.dmg</span>
</a>
<a class="op-card" href="install/#linux" data-os="linux">
<span class="op-card__badge">Su sistema</span>
<span class="op-card__icon"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m4 17 6-6-6-6"/><path d="M12 19h8"/></svg></span>
<span class="op-card__name">Linux</span>
<span class="op-card__text">Paquete nativo con acceso directo .desktop para su menú.</span>
<span class="op-card__file">OpenPixStudio.tar.gz</span>
</a>
</div>

<p class="op-download__note">¿Prefiere compilarlo? <a href="install/#desde-las-fuentes">Compile desde las fuentes</a> con <code>./build-package.sh</code> o <code>build-installer.cmd</code>.</p>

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
