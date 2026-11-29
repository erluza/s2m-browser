# S2M Browser

Navegador de texto primero para PlayStation 2, con una interfaz similar a
Chrome y soporte de imágenes. Código original, licencia MIT.

![S2M Browser en PCSX2](docs/screenshot-ps2.png)

La primera web de la historia servida por HTTP en la consola. El índice
con imágenes y el chrome completo:

![Índice con imágenes](docs/screenshot-index.png)

## Estado

- **Host (Linux):** compila y renderiza HTML, CSS inline, tablas, listas,
  formularios, enlaces e imágenes PNG/JPEG/GIF/BMP. Descarga `http://`,
  sigue redirecciones y decodifica `chunked`.
- **PS2:** ELF independiente que corre en PCSX2. Renderiza a 640x448 con
  gsKit, lee el pad, navega, dibuja imágenes y descarga páginas HTTP.
- **Red en PS2:** IPv4 + DHCP + DNS, con fallback a 1.1.1.1. El botón L2
  carga la URL de `host:corpus/url.txt` o `mass:/S2M/url.txt`. HTTPS,
  cookies y redirecciones quedan para el proxy.
- **JS:** no hay intérprete en la consola. La hoja de ruta lo resuelve por
  proxy/display list, como UC Browser Java.
- **Red:** HTTP/1.1 directo, sin TLS. El proxy es el siguiente paso para
  HTTPS, cookies y sitios que no degradan.

No es un port de UC Browser: UC es propietario y no se usó su bytecode.
S2M es una reimplementación clean-room informada por el análisis de su
diseño; ver `docs/ucbrowser-java-941.md`.

## Características

- Motor HTML tolerante: `html/head/body/title`, párrafos, `h1..h6`, listas,
  tablas simples, `pre`, `blockquote`, enlaces, formularios (visualización),
  imágenes, entidades y Latin-1.
- Layout entero, sin coma flotante: wrap por palabras, corte duro, líneas
  centradas/derecha, alineación de listas y celdas.
- Fuente de página 8x16 (ASCII + Latin-1) y fuente UI proporcional para el
  chrome. Sin fuentes vectoriales en la consola.
- Imágenes con alfa y escalado nearest-neighbor. El decodificador es
  `stb_image` (PNG, JPEG, GIF, BMP).
- Chrome oscuro: pestaña, barra de herramientas, omnibox, estrella, menú,
  iconos Font Awesome y burbuja de enlace.
- Historial atrás/adelante, recarga y marcador visual.
- Host: `s2m-host` con salida `layout.txt` y PPM para pruebas deterministas.
- PS2: arena de 6 MB, framebuffer 640x448x32, un solo buffer GS y
  actualización por textura.

## Controles (PS2)

| Botón | Acción |
|---|---|
| D-pad arriba/abajo | Scroll de la página |
| D-pad izquierda/derecha | Seleccionar enlace anterior/siguiente |
| Cruz | Abrir enlace seleccionado |
| Triángulo | Atrás |
| Cuadrado | Adelante |
| Círculo | Recargar |
| L1 / R1 | Página arriba / abajo |
| L2 | Cargar la URL de `url.txt` (red) |
| Select | Alternar estrella |
| Start | Salir |

Para probar en PCSX2 con teclado hay que mapear `[Pad1]` a
`Keyboard/Up`, `Keyboard/Down`, `Keyboard/X`, `Keyboard/D`, `Keyboard/S`,
`Keyboard/C`, `Keyboard/Return`; el perfil por defecto usa un gamepad SDL.

## Red en PS2

Editá `corpus/url.txt` (o `mass:/S2M/url.txt`) con una URL `http://` y
presioná L2. El ELF carga los IRX de red embebidos (`ps2dev9`, `netman`,
`smap`), pide DHCP, resuelve DNS y descarga la página. Las imágenes
relativas también se piden por HTTP. `url.txt` de ejemplo apunta a
`http://info.cern.ch/`.

La primera conexión puede tardar unos segundos (link + DHCP). El cliente
usa `connect` no bloqueante con timeout de 5 s y `select` de 8 s para
lectura; un host inalcanzable muestra el error en la burbuja inferior en
lugar de congelar la consola. Detalles en `docs/NETWORK.md`.

## Compilar en host

```sh
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host -j
./build/host/s2m-tests
```

Previsualizar el chrome y la página (PPM):

```sh
./build/host/s2m-host --chrome --ppm page.ppm corpus/index.html
ffmpeg -y -i page.ppm page.png
```

Abrir una URL HTTP:

```sh
./build/host/s2m-host --chrome --ppm page.ppm http://example.com/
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

Genera `s2m.elf`. Para correrlo headless con PCSX2 se usa el mismo esquema
de `fawps2_ps2/docs/PCSX2_headless_AUR.md`:

```sh
Xvfb :99 -screen 0 1280x800x24 -ac +extension GLX +render -noreset &
DISPLAY=:99 QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 \
  pcsx2-qt -datapath /tmp/pcsx2-s2m -nofullscreen -fastboot s2m.elf
```

`F8` dentro de PCSX2 guarda un screenshot nativo en `snaps/`. El script
`tools/pcsx2_smoke.sh` arma el perfil aislado, arranca Xvfb/PCSX2 y guarda
una captura:

```sh
tools/pcsx2_smoke.sh ./s2m.elf snapshots/ps2.png
```

## Estructura

```
include/s2m.h        API del motor
src/arena.c          arena, strings, UTF-8 -> Latin-1
src/html.c           tokenizer, árbol, estilos de etiqueta, entidades
src/layout.c         bloques, inline, wrap, listas, tablas, imágenes
src/render.c         framebuffer, texto, imágenes, temas claro/oscuro
src/chrome.c         pestaña, toolbar, omnibox, iconos
src/image.c          stb_image, decode a ARGB, carga de <img>
src/http.c           cliente HTTP/1.1 del host
src/host_main.c      CLI de escritorio
src/ps2_main.c       plataforma PS2 (gsKit, pad, GS)
assets/              fuente 8x16, fuente UI, iconos, licencias
corpus/              páginas e imágenes de prueba
docs/                arquitectura, UI, roadmap y análisis UC
```

## Límites conocidos

- Sin JavaScript, sin CSS de autor (`<style>` se ignora), sin cookies, sin
  TLS, sin HTTP/2.
- En PS2 no hay redirecciones HTTP todavía: un 3xx se informa como error.
- El DNS de PCSX2 no siempre responde; se reintenta con 1.1.1.1.
- Tablas: grilla simple, sin `colspan/rowspan` real.
- Texto en Latin-1; UTF-8 se transcode y los caracteres fuera de Latin-1
  se reemplazan.
- Sin fuentes vectoriales ni tipografías web.
- En PS2, la red y el proxy todavía no están conectados.

## Créditos y licencias

- Código: MIT (ver `LICENSE`).
- Iconos: Font Awesome Free 6.x, CC BY 4.0 (ver
  `assets/FONT-AWESOME-LICENSE.txt`).
- Fuente UI: Noto Sans, SIL OFL 1.1.
- Fuente de página: bitmap generado de Noto Sans Mono, OFL 1.1.
- Imágenes: `stb_image` de Sean Barrett, dominio público/MIT.
- Red PS2: módulos `ps2dev9.irx`, `netman.irx` y `smap.irx` de ps2sdk,
  Academic Free License 2.0 (`assets/PS2SDK-LICENSE.txt`).
- Análisis de referencia: `docs/ucbrowser-java-941.md` (sin código de UC).
