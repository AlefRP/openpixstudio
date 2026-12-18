# Su espacio de trabajo

OpenPix Studio guarda sus documentos donde usted los puso y nada más. Todo lo que el programa
necesita — lo que usted elige en Preferencias, las copias que hace mientras trabaja, el
registro que escribe cuando algo sale mal — vive en el lugar que cada sistema reserva para
eso. Esta página dice dónde, para que pueda respaldarlo, llevarlo a otra máquina o
sencillamente tirarlo.

## Dónde vive cada cosa

El programa no inventa ninguna carpeta. Le pregunta al sistema dónde van los ajustes y los
datos de aplicación y usa la respuesta, y por eso las rutas cambian:

| Qué | Windows | macOS | Linux |
| --- | --- | --- | --- |
| Preferencias | `HKCU\Software\OpenPixStudio\OpenPixStudio` | `~/Library/Preferences/` | `~/.config/OpenPixStudio/` |
| Copias de recuperación | `%APPDATA%\OpenPixStudio\OpenPixStudio\` | `~/Library/Application Support/OpenPixStudio/` | `~/.local/share/OpenPixStudio/` |
| Registros de fallo | `%LOCALAPPDATA%\OpenPixStudio\logs\` | `~/Library/Logs/OpenPixStudio/` | `~/.local/state/openpixstudio/logs/` |
| Archivo de control | `%LOCALAPPDATA%\OpenPixStudio\` | `~/Library/Application Support/OpenPixStudio/` | `$XDG_RUNTIME_DIR/openpixstudio/` |

En Windows las preferencias son lo único que no es un archivo: Qt las guarda en el registro,
bajo la clave de arriba — `HKCU` es `HKEY_CURRENT_USER`. En los otros dos son un archivo de texto que usted puede abrir y leer.

Dentro de la carpeta de datos el nombre aparece dos veces — `OpenPixStudio/OpenPixStudio` —
porque la organización y la aplicación se llaman igual, y las copias están en una subcarpeta
`recuperacao` de ella.

Nada de esto guarda sus imágenes. Borrar cualquiera de estos lugares cuesta ajustes y copias
aún sin guardar, nunca un documento que usted mismo guardó.

## Qué guardan las preferencias

Preferencias tiene cuatro secciones y un campo de búsqueda, porque un ajuste que no se
encuentra es igual a un ajuste que no existe. Los cambios valen al instante — no hay botón
Aceptar que se le pueda olvidar.

**Interfaz** es el idioma, el tema y el color de acento. El idioma vale al abrir el programa de
nuevo; la ventana abierta sigue como está, en vez de redibujarse a su alrededor en mitad de una
edición. El acento se usa con mesura — la pestaña activa, la herramienta activa, el botón
principal —, para señalar lo que usted está haciendo en lugar de colorearlo todo.

**Lienzo** es el ajuste magnético: si los puntos cercanos a una línea se enganchan a ella,
hasta 8 píxeles de pantalla, y qué líneas cuentan — guías, cuadrícula y los límites del
documento. La cuadrícula solo atrae mientras está a la vista, así que activarla en Ver hace dos
cosas a la vez.

**Archivos** es la calidad JPEG con la que arranca el diálogo Exportar, cada cuánto se hacen
las copias de recuperación, y la lista de archivos recientes, con un botón para vaciarla.

**Automatización** es un solo interruptor, apagado hasta que usted lo encienda: si la línea de
comandos puede conducir esta ventana. La [página de automatización](automation.md) cuenta qué
abre eso y qué se niega a hacer.

## Copias de recuperación

Cada dos minutos, cada documento que usted cambió desde la última copia se graba como un
archivo `.opx` en la carpeta de datos de arriba. La copia no cambia la ruta de su documento ni
lo marca como guardado: es una copia, no un guardado, y la barra de título sigue diciendo la
verdad sobre lo que no se ha guardado.

Puede fijar el intervalo entre un minuto y sesenta, o apagarlo, en Archivos. Dos minutos es lo
predeterminado por ser corto como para que perder ese tanto de trabajo sea una molestia y no
una pérdida, y largo como para que un documento grande no se esté grabando todo el tiempo.

Un documento guardado o cerrado borra su propia copia. Así que, en el uso normal, la carpeta
está vacía la mayor parte del tiempo, y lo que hay en ella es solo lo que aún no se guardó.

## Cuando el programa se cierra sin avisar

Cada ejecución del programa tiene su propio índice de copias y mantiene un bloqueo sobre él.
Así es como, al abrir, el programa distingue las copias de una ejecución que terminó bien de
las de una que no — una caída, un corte de luz, un cierre forzado.

Si encuentra las del segundo tipo, se las ofrece:

> OpenPix Studio se cerró sin guardar estos documentos. ¿Recuperar las copias automáticas?

con tres respuestas. **Recuperar** abre los documentos, sin guardar y con los nombres que
tenían, para que usted los mire y los guarde donde quiera. **Descartar** borra las copias.
**Después** lo deja todo como está y vuelve a preguntar la próxima vez — que es la respuesta
correcta cuando no está seguro, porque no cuesta nada.

La pregunta solo aparece cuando hay algo que ofrecer. Un cierre limpio no deja nada atrás sobre
lo que preguntar.

## Cuando algo sale mal

Una aplicación empaquetada no tiene consola, así que un error sin adónde ir simplemente se
desvanecería. En su lugar, un error no atendido se escribe en la carpeta de registros de
arriba, un archivo por día, y el programa le avisa una vez de que ocurrió, en vez de abrir una
ventana por cada error.

El registro guarda el traceback, la versión y el sistema — lo que un informe de fallo necesita.
No guarda imágenes ni contenido de documentos. El registro de un día se detiene en un megabyte
y continúa en un archivo numerado, hasta ocho de ellos, para que un error que se repite en
bucle no le llene el disco.

Si el programa no abre de ninguna manera, el registro es el primer lugar donde mirar, y adjuntar
el archivo del día a un [informe de fallo](contributing.md) ahorra una ronda de preguntas.

## Empezar de cero

Para dejar el programa como llegó, sin tocar los documentos que usted guardó: ciérrelo, borre
las preferencias — la clave del registro en Windows, el archivo en macOS y Linux — y ábralo de
nuevo. Vuelve con el tema predeterminado, el idioma predeterminado de su sistema, la lista de
recientes vacía y el interruptor de automatización apagado.

Borrar también la carpeta de datos tira las copias de recuperación que sigan ahí, lo que solo
importa si hay un documento esperando a ser recuperado.
