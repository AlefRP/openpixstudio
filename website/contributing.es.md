---
description: >-
  Contribuya a OpenPix Studio: la organización del repositorio, las fronteras entre el motor C11 y la interfaz Qt 6, y cómo compilar, probar y documentar.
---

# Contribuir

## Organización del repositorio

```text
src/             motor C, E/S, operaciones del editor y la ABI
ui/              paquete Qt: components/, dialogs/, features/ y coordinación
assets/          marca OpenPix Studio, iconos vectoriales de origen e imágenes del README
tests/           pruebas nativas y de integración con Qt
tools/           preparación, compilación, ejecución, paquete y generación de recursos
cmake/           funciones de compilación
specs/           contratos funcionales y hoja de ruta (en portugués)
docs/            arquitectura, plataformas y avisos de dependencias
website/         las páginas de este sitio
```

## Arquitectura modular

OpenPix Studio es un monolito modular: cada módulo solo depende de los que están por debajo, y
`tools/check_architecture.py` falla si un include o un import sube de nivel.

```text
C:       core <- io <- editor <- bridge
Python:  paths, themes <- brand, style, native, translations <- components
         <- dialogs <- features <- window <- main, installer
```

El procesamiento de píxeles, la composición, la pintura, las transformaciones y el historial
viven en **C**. Qt aporta los widgets, el lienzo y el renderizado nativo de fuentes. Solo
`ui/native.py` carga la biblioteca y conoce la ABI `qx_*`; el puente valida toda entrada
(índices, números no finitos, rutas) y siempre devuelve JSON válido. Qt es el único frontend.

Los detalles están en `docs/architecture.md`, y lo que cambia de un sistema a otro — ventana,
paquete y qué se verificó dónde — está en `docs/platforms.md`.

## Compilar y probar

Un solo comando lo verifica todo, igual en los tres sistemas:

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/check.ps1
    ```

=== "Linux y macOS"

    ```sh
    tools/openpixstudio.sh check
    ```

Cubre las fronteras entre módulos, una compilación con las advertencias como errores, las
pruebas nativas en Release y en Debug (que comprueba las invariantes del historial) y las
pruebas de la interfaz.

Para ejecutar las partes por separado, cargue antes las rutas generadas:

=== "Windows"

    ```powershell
    . .\tools\workspace-paths.ps1
    ```

=== "Linux y macOS"

    ```sh
    . tools/workspace-paths.sh
    ```

```powershell
ctest --test-dir $OpenPixStudioBuildDir --output-on-failure
```

```powershell
& $OpenPixStudioPython -B -m unittest discover -s tests -p "test_*.py"
```

Un cambio debe verificar los casos que afecta: píxeles, transparencia, selección, bloqueo,
deshacer/rehacer y fallos que no dejen una edición a medias. Los cambios visuales deben
comprobarse en los dos temas, en ventanas pequeñas, en los diálogos y con otros valores de
DPI — una prueba de geometría no sustituye a mirar la imagen.

## Este sitio

Las páginas están en `website/` como Markdown: `install.md` es el inglés (el idioma por
defecto), `install.pt.md` el portugués e `install.es.md` el español. Genérelas o véalas en
vista previa con el conductor:

```sh
python tools/openpixstudio.py docs --serve
```

La compilación ocurre fuera del árbol de fuentes, como todo archivo generado. Un push a `main`
dispara `.github/workflows/docs.yml`, que compila igual y publica en GitHub Pages — así que
actualizar la documentación en un commit actualiza el sitio.

Mantenga las páginas en los tres idiomas, y mantenga el inglés como origen: escríbalo primero
ahí y luego lleve el cambio a `*.pt.md` y `*.es.md`.

## Créditos

La organización de las herramientas sigue convenciones habituales entre editores de imagen y
la arquitectura pública de
[PhotoCraft](https://github.com/storytold/photocraft/blob/main/docs/architecture.md). Los
temas parten de la jerarquía tonal de
[VS Code](https://code.visualstudio.com/api/references/theme-color) como referencia, con
diseño e implementación propios; los iconos son [Lucide](https://lucide.dev) (ISC) con iconos
propios en la misma rejilla.

## Licencia { #licencia }

OpenPix Studio es software libre y de código abierto bajo la [Licencia MIT](https://github.com/AlefRP/open-pix-studio/blob/main/LICENSE).
Puede usarlo, cambiarlo y redistribuirlo, también comercialmente, siempre que el aviso de
derechos de autor lo acompañe.

### Avisos de terceros { #avisos-de-terceros }

La interfaz usa **Qt 6** mediante PySide6 bajo la **LGPLv3**: el enlace es dinámico y puede
sustituirlo. Las bibliotecas C en `third_party` y los iconos conservan sus propias
licencias, listadas en
[third_party/README.md](https://github.com/AlefRP/open-pix-studio/blob/main/third_party/README.md) y
[docs/qt-notices](https://github.com/AlefRP/open-pix-studio/blob/main/docs/qt-notices/README.md).
