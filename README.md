# S2M Browser

Navegador para PlayStation 2 con motor propio de texto, imágenes, red HTTP,
teclado y mouse USB, y una interfaz estilo Chrome. Licencia MIT.

![S2M Browser en PCSX2](docs/screenshot-ps2.png)

La omnibox funciona de verdad:

![URL tipeada](docs/screenshot-url.png)

Opciones y favoritos reales:

![Opciones](docs/screenshot-options.png)

## Estado

- **PS2:** ELF independiente. Pantalla de carga, index nativo, HTML/CSS
  inline, imágenes, HTTP/1.1, teclado/mouse USB, opciones y persistencia.
- **Host:** el mismo motor compila para Linux con preview de UI, dump de
  layout y PPM.
- **Red:** HTTP directo, DHCP y DNS. HTTPS queda para el proxy.
- **JS:** sin intérprete en la consola; la hoja de ruta lo resuelve por
  proxy/display list.

No es un port de UC Browser: UC es propietario y no se usó su bytecode.
El diseño se informó con `docs/ucbrowser-java-941.md`.

## Arranque

1. Pantalla de carga con progreso y textos en inglés.
2. Se cargan settings/bookmarks/history.
3. Se inicializan teclado y mouse USB.
4. Se levanta la red (DHCP + DNS) si `Network on boot` está activo.
5. Se prepara el index y se entra al navegador.

## Características

- Motor HTML tolerante: párrafos, títulos, listas, tablas, `pre`,
  `blockquote`, enlaces, formularios, imágenes y entidades.
- Layout entero: wrap por palabras, corte duro, alineación, listas,
  tablas y formularios.
- Imágenes PNG/JPEG/GIF/BMP con alfa y escalado (`stb_image`).
- Chrome oscuro: pestaña, toolbar, omnibox, estrella, menú, iconos Font
  Awesome y burbuja de enlace.
- Omnibox editable con teclado: cursor, selección, Ctrl+A/C/V/X, Enter.
- Teclado USB: letras, números, puntuación, Shift, Caps Lock, Ctrl,
  Backspace, Delete, flechas, Home/End y repetición.
- Mouse USB: cursor, movimiento, rueda y botones; clic en enlaces, chrome
  y opciones.
- Opciones reales: imágenes, tema oscuro, scrollbar, red al arrancar,
  página de inicio, home URL, proxy, limpiar historial, reset.
- Bookmarks con estrella, alta/baja, apertura y persistencia.
- Historial de navegación con apertura y borrado.
- Red: HTTP/1.1, `Content-Length`, `chunked`, timeouts y proxy HTTP.

## Controles

| Entrada | Acción |
|---|---|
| D-pad arriba/abajo | Scroll |
| D-pad izquierda/derecha | Seleccionar enlace |
| Cruz | Abrir enlace / confirmar / enviar URL |
| Triángulo | Atrás |
| Cuadrado | Adelante; en Bookmarks, borrar |
| Círculo | Recargar; volver en opciones |
| L1 / R1 | Página arriba/abajo; en opciones, cambiar pestaña |
| L2 | Enfocar la omnibox |
| R2 | Agregar/quitar bookmark |
| Select | Abrir opciones |
| Start | Salir |
| Ctrl+L | Enfocar omnibox |
| Ctrl+R | Recargar |
| Ctrl+D | Bookmark |
| Ctrl+O | Opciones |
| Ctrl+H | Home |
| Mouse | Clic en chrome, enlaces, bookmarks, opciones; rueda = scroll |

En PCSX2, para teclado/mouse USB: `[USB1] Type = hidkbd`,
`[USB2] Type = hidmouse`. El pad por defecto usa un gamepad SDL; para
probar con teclado se mapea `[Pad1]` a teclas.

## Compilar en host

```sh
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host -j
./build/host/s2m-tests
```

Previews:

```sh
./build/host/s2m-host --ui loading --ppm loading.ppm
./build/host/s2m-host --ui start --ppm start.ppm
./build/host/s2m-host --ui options --ppm options.ppm
./build/host/s2m-host --chrome --ppm page.ppm corpus/index.html
```

## Compilar para PS2

Requiere ps2dev con ps2sdk y gsKit:

```sh
export PS2DEV=$HOME/ps2dev
export PS2SDK=$PS2DEV/ps2sdk
export GSKIT=$PS2DEV/gsKit
export PATH=$PS2DEV/ee/bin:$PS2DEV/bin:$PATH
make -f Makefile.ps2
```

Genera `s2m.elf` (~3.5 MB con símbolos). Los IRX de red, teclado y mouse
van embebidos; no hacen falta archivos externos.

## Persistencia

Se intenta, en orden:

1. `mass:/S2M/settings.ini`, `bookmarks.txt`, `history.txt`
2. `mc0:/S2M/...`
3. `host:settings.ini` (PCSX2/hostfs)

Si ninguno es escribible, la app avisa y mantiene los cambios en memoria.
En PCSX2 con hostfs se escribe en el directorio de trabajo del emulador.

## Estructura

```
src/ps2_main.c      arranque, vistas, eventos, URL, opciones
src/ps2_input.c     USB HID teclado/mouse
src/textinput.c     editor de texto
src/settings.c      settings, bookmarks, history, persistencia
src/ui.c            carga, index, opciones, cursor
src/ps2_net.c       DHCP, DNS, HTTP, proxy
src/chrome.c        pestaña, toolbar, omnibox
src/html.c          parser y estilos
src/layout.c        layout, imágenes, tablas
src/render.c        framebuffer, texto, tema
```

## Límites actuales

- HTTPS/CONNECT y cookies: pendientes; el proxy es el camino.
- Redirecciones HTTP en PS2: se informan como error.
- Una sola pestaña; el `+` vuelve al index.
- Sin CSS de autor (`<style>` se ignora), sin JS, sin fuentes vectoriales.
- Texto en Latin-1; UTF-8 se transcode.
- La prueba física de mouse USB queda pendiente; el driver y el cursor
  están implementados.

## Créditos

- Código: MIT (`LICENSE`).
- Iconos: Font Awesome Free 6.x, CC BY 4.0.
- Fuente UI: Noto Sans; fuente de página: bitmap de Noto Sans Mono; OFL.
- Imágenes: `stb_image`, dominio público/MIT.
- IRX de red/input: ps2sdk, Academic Free License 2.0.
- Entrada USB y semántica de edición inspiradas en OptiCraft Heritage
  (MIT). No se copió el motor del juego.
- Análisis de referencia: `docs/ucbrowser-java-941.md`.

Plan detallado y estado: `docs/PLAN.md`.
