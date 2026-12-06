<h1 align="center">S2M Browser</h1>

<p align="center">
  Un navegador web para <strong>PlayStation 2</strong>, escrito en C.<br>
  Motor HTML5 y CSS propio sobre gsKit y ps2sdk, con red HTTP, teclado y mouse USB.
</p>

<p align="center">
  <a href="https://github.com/erluza/s2m-browser/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/erluza/s2m-browser/actions/workflows/ci.yml/badge.svg"></a>
  <img alt="Release" src="https://img.shields.io/badge/release-0.6.2-blue">
  <img alt="Platform" src="https://img.shields.io/badge/platform-PlayStation%202-003791">
  <img alt="Language" src="https://img.shields.io/badge/language-C11-555">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-green"></a>
</p>

<p align="center">
  <a href="#qué-es">Qué es</a> ·
  <a href="#capturas">Capturas</a> ·
  <a href="#características">Características</a> ·
  <a href="#compilar">Compilar</a> ·
  <a href="#controles">Controles</a> ·
  <a href="#arquitectura">Arquitectura</a> ·
  <a href="#límites">Límites</a> ·
  <a href="#documentación">Documentación</a>
</p>

---

<p align="center">
  <img src="docs/screenshot-ps2.png" alt="S2M Browser ejecutándose en PCSX2 a 720x480" width="80%">
</p>

---

S2M Browser es un navegador independiente para PlayStation 2: no es un port de
UC Browser ni de NetSurf. Compila el mismo motor para Linux (preview de UI,
dump de layout y PPM) y para la consola como un ELF autónomo de 720x480 con
switch a un viewport 4:3.

La versión actual es **0.6.2**. El guestbook de The Old Net envía un **POST
real**; el resto de los formularios POST queda en modo demo.

## Contenido

- [Qué es](#qué-es)
- [Capturas](#capturas)
- [Características](#características)
- [Compilar](#compilar)
- [Uso rápido](#uso-rápido)
- [Controles](#controles)
- [Arquitectura](#arquitectura)
- [Límites](#límites)
- [Documentación](#documentación)
- [Créditos](#créditos)
- [Licencia](#licencia)

## Qué es

S2M Browser implementa su propio pipeline de render sobre la Graphics
Synthesizer de la PS2:

```
HTTP → HTML5 (Hubbub) → CSS (libcss) → layout → framebuffer → GS
```

- **HTML5 real** con libhubbub: etiquetas implícitas, tablas con *foster
  parenting*, adopción de formato, entidades y etiquetas personalizadas.
- **CSS real** con libcss: selectores, cascada, especificidad, herencia,
  `!important` y media queries de pantalla.
- **Red** HTTP/1.1 sobre IPv4, DHCP, DNS, cookies de sesión, redirecciones y
  un proxy opcional que ejecuta JavaScript con Chromium headless.
- **Entrada** por pad, teclado USB, mouse USB, teclado virtual y mouse
  virtual.
- **Interfaz Hull** con pestañas, omnibox, bookmarks, historial y opciones.

No hay sistema operativo de por medio: el ELF se ejecuta directo sobre el
runtime de PS2 y dibuja con gsKit.

## Capturas

<p align="center">
  <img src="docs/screenshot-tabs.png" alt="Dos pestañas abiertas" width="49%">
  <img src="docs/screenshot-menu.png" alt="Menú de la barra superior" width="49%">
</p>

<p align="center">
  <img src="docs/screenshot-lite.png" alt="Página /lite servida y renderizada" width="49%">
  <img src="docs/screenshot-options.png" alt="Pantalla de opciones" width="49%">
</p>

| | |
|---|---|
| ![Teclado virtual](docs/screenshot-vk.png) | ![Fila de acciones del teclado virtual](docs/screenshot-vk-actions.png) |
| ![Mouse virtual](docs/screenshot-vm.png) | ![Viewport 4:3](docs/screenshot-43.png) |
| ![HTML5 con Hubbub](docs/screenshot-html5.png) | ![CSS con libcss](docs/screenshot-css.png) |
| ![Guestbook](docs/screenshot-guestbook.png) | ![Formulario del guestbook](docs/screenshot-guestbook-form.png) |

<p align="center">
  <img src="docs/screenshot-emoji.png" alt="Emoji a color y tipografías con antialiasing" width="60%">
</p>

## Características

### Motor y render

- Parser HTML5 con **Hubbub** (MIT, de NetSurf) y fallback al parser legacy.
- **libcss** para `<style>` y `<link rel="stylesheet">`.
- Párrafos, títulos, listas, tablas, `pre`, `blockquote`, enlaces,
  formularios, imágenes y entidades.
- Imágenes PNG/JPEG/GIF/BMP con alfa y escalado (`stb_image`).
- Fuente de página **Noto Sans Mono 8x16** con antialiasing de 4 bits,
  regular y bold; fuente de UI **Noto Sans 13 px**.
- **76 emoji a color** de Noto Color Emoji, 16x16.
- Tema claro/oscuro, scrollbar y selección de enlaces.
- **Anti-congelado:** límite de 512 KB por página, 20.000 nodos, 4 imágenes de
  contenido y 64 etiquetas `<img>`. Si el sitio excede el presupuesto, muestra
  un modal y vuelve a la start page.
- **Mouse independiente del render:** mover el cursor no vuelve a maquetar la
  página.

### Hull y navegación

- Barra superior oscura con pestañas, toolbar, omnibox, estrella, menú e
  iconos Font Awesome.
- Hasta **cuatro pestañas** con título, URL, scroll, selección e historial
  propios.
- Omnibox editable con cursor, selección, `Ctrl+A/C/V/X`, Home/End y clic.
- Normalización de `dominio.tld` y `dominio.tld:puerto` a `http://...`.
- Index nativo con logo, campo de dirección y bookmarks.
- Menú con New tab, Reload, Bookmark, Home, Bookmarks, History, Settings,
  About, Close tab y Exit.

### Formularios

| Control HTML | Acción |
|---|---|
| `<a href>` (texto o imagen) | Navega a la URL resuelta; los placeholders `[alt]` también |
| Submit de formulario GET | Navega con la query completa (hidden, select, check/radio) |
| Enter en input de texto | Activa el primer submit del formulario |
| Submit del guestbook | **POST real** con `application/x-www-form-urlencoded` |
| Otro submit POST o con `<textarea>` | Modal de demo; no se envía |
| Reset | Restaura los valores iniciales |
| `button type=button` | Sin acción; muestra "This button has no action" |
| Select | Muestra el `selected` y cicla opciones al activarlo |
| Checkbox / radio | Marca/desmarca; los radios del mismo grupo son exclusivos |

### Teclado y mouse virtual

- Teclado de 4 filas × 11 columnas más Shift, Space, Del, Enter y Close.
- Se abre al enfocar cualquier campo de texto; Select lo abre/cierra a mano.
- Vista previa del campo activo dentro del panel.
- El D-pad recorre también la fila de acciones.
- Mouse virtual opcional con el stick izquierdo y **Cruz** como click.

### Red

- HTTP/1.1 sobre IPv4, DHCP y DNS con fallback `1.1.1.1`.
- `Content-Length`, `Transfer-Encoding: chunked`, timeouts y tope de 1 MB.
- **Cookies** de sesión en RAM (máximo 64), con dominio, path y
  `Max-Age=0`.
- **Redirecciones** 301/302/303/307/308, hasta cinco saltos.
- Proxy HTTP opcional con URL absoluta en la request line.

### JS por proxy

`proxy/s2m_proxy.py` usa Chromium headless (`--dump-dom`) para ejecutar
JavaScript, quitar `<script>` y devolver el DOM final. Los assets pasan sin
ejecución. Incluye autotest:

```sh
python3 proxy/s2m_proxy.py --selftest
```

## Compilar

### Host (Linux)

Requisitos: CMake ≥ 3.16 y un compilador C11.

```sh
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host -j"$(nproc)"
ctest --test-dir build/host --output-on-failure
```

Previews:

```sh
./build/host/s2m-host --ui loading --ppm loading.ppm
./build/host/s2m-host --ui start  --ppm start.ppm
./build/host/s2m-host --hull --ppm page.ppm corpus/index.html
```

### PlayStation 2

Requiere [ps2dev](https://github.com/ps2dev/ps2dev) con `ps2sdk` y `gsKit`:

```sh
export PS2DEV="$HOME/ps2dev"
export PS2SDK="$PS2DEV/ps2sdk"
export GSKIT="$PS2DEV/gsKit"
export PATH="$PS2DEV/ee/bin:$PS2DEV/bin:$PATH"

make -f Makefile.ps2 -j"$(nproc)"
```

Genera `s2m.elf` (≈11 MB con símbolos; ≈1,6 MB stripped). Los IRX de red,
teclado y mouse van embebidos: no hacen falta archivos externos.

### Integración continua

`.github/workflows/ci.yml` compila y prueba en cada push y pull request:

- **Host:** CMake + `ctest` en Ubuntu.
- **PS2:** `make -f Makefile.ps2` dentro de la imagen `ps2dev/ps2dev`, y
  publica `s2m.elf` como artefacto.

### Regenerar fuentes y páginas

Los atlases están versionados en `assets/` y `src/demo_pages.h`. Para
regenerarlos hacen falta Pillow y las fuentes Noto del sistema:

```sh
python3 tools/gen_fonts.py
python3 tools/gen_emoji.py
python3 tools/gen_pages.py
```

Detalles y licencias: [`docs/FONTS.md`](docs/FONTS.md).

## Uso rápido

### PCSX2

Para teclado y mouse USB:

```ini
[USB1]
Type = hidkbd

[USB2]
Type = hidmouse
```

El pad por defecto usa un gamepad SDL; para probar con teclado, mapeá `[Pad1]`
a teclas. Las teclas sintéticas con XTest deben mantenerse presionadas unos
150–200 ms: PCSX2 no ve un `KeyPress`/`KeyRelease` instantáneo.

### Persistencia

Se intenta, en orden:

1. `host:settings.ini` (PCSX2 / ps2link)
2. `mc0:/S2M/settings.ini`
3. `mass:/S2M/settings.ini`

En PCSX2 con hostfs se escribe en el directorio de trabajo del emulador. En
hardware real, si no hay `host:`, cae a memory card y después a USB. Si
ninguno es escribible, la app avisa y mantiene los cambios en memoria.

## Controles

| Entrada | Acción |
|---|---|
| D-pad arriba/abajo | Scroll; en opciones/index, mover selección |
| D-pad izquierda/derecha | Seleccionar enlace; en opciones, cambiar toggles |
| Cruz | Abrir enlace / confirmar / enviar URL / escribir en el VK |
| Triángulo | Atrás; en el VK, Enter |
| Cuadrado | Adelante; en Bookmarks, borrar; en el VK, borrar |
| Círculo | Recargar; volver en opciones; cerrar el VK |
| L1 / R1 | Página arriba/abajo; cambiar pestaña de opciones; Shift/espacio en el VK |
| L2 | Enfocar la omnibox |
| R2 | Agregar/quitar bookmark |
| L3 / R3 | Pestaña anterior / siguiente |
| Select | Abrir opciones; abrir/cerrar el VK mientras editás |
| Start | Salir; en el VK, cerrar |
| Ctrl+L | Enfocar omnibox |
| Ctrl+R | Recargar |
| Ctrl+D | Bookmark |
| Ctrl+O | Opciones |
| Ctrl+P | Cambiar modo de proxy (Off / Auto HTTPS / Todo por proxy) |
| Ctrl+H | Home |
| Ctrl+T / Ctrl+W | Nueva pestaña / cerrar pestaña |
| Ctrl+M | Abrir/cerrar el menú superior |
| Ctrl+Tab / Ctrl+Shift+Tab | Siguiente / anterior pestaña |
| Mouse | Clic en hull, enlaces, bookmarks, opciones; rueda = scroll |
| Stick izquierdo | Mueve el cursor virtual; Cruz = click izquierdo |
| Stick derecho | Rueda del mouse: scroll arriba/abajo |
| Tab / R3 | Siguiente campo de formulario; Shift+Tab / L3 anterior |
| Enter / Cruz en botón | GET: navega; guestbook: POST real; otro POST/mensaje: modal demo |

## Arquitectura

| Ruta | Contenido |
|---|---|
| `src/ps2_main.c` | Arranque, pestañas, vistas, eventos, URL, opciones |
| `src/ps2_input.c` | Entrada USB HID de teclado y mouse |
| `src/textinput.c` | Editor de texto |
| `src/settings.c` | Settings, bookmarks, historial y persistencia |
| `src/ui.c` | Carga, index, opciones, VK y cursor |
| `src/ps2_net.c` | DHCP, DNS, HTTP, proxy, cookies y redirecciones |
| `src/hull.c` | Pestañas, toolbar y omnibox |
| `src/emoji.c` | Tabla de emoji y tokens |
| `src/css.c` | Adaptador libcss → `S2M_Style` |
| `src/html.c` | Parser legacy, captura de `<style>` y defaults |
| `src/html5.c` | HTML5 con Hubbub → `S2M_Node` |
| `src/layout.c` | Layout, imágenes y tablas |
| `src/render.c` | Framebuffer, texto y tema |
| `third_party/netsurf` | libcss, libparserutils, libwapcaplet y libhubbub (MIT) |
| `proxy/s2m_proxy.py` | Proxy JS con Chromium headless |

## Límites

<details>
<summary>Ver la lista completa de límites actuales</summary>

- **HTTPS/CONNECT:** no implementado en la consola. El proxy actual sólo
  maneja HTTP; para HTTPS hace falta un proxy que termine TLS.
- **JS:** sólo por proxy. No hay intérprete en la PS2.
- **Proxy en PCSX2:** la NAT `Sockets` no siempre puede alcanzar la LAN del
  host; probar con un VPS o una IP alcanzable.
- **Mouse USB:** driver, cursor, botones y rueda implementados; la prueba
  física con un mouse USB sigue pendiente.
- **Texto:** la salida de Hubbub es UTF-8, pero el render sigue en Latin-1 más
  76 emoji; otros code points se muestran como `?`. Sin fuentes web ni CJK.
- **HTML5:** Hubbub construye el árbol; no hay scripts ni sandbox de DOM.
  Límite de 20.000 nodos por página.
- **Formularios:** los GET se envían como URL. El guestbook hace POST real; el
  resto de los POST y los formularios con textarea quedan en modo demo. No hay
  file upload ni validación de campos.
- **Fondos:** sólo `body background` y colores de tabla; no hay
  `background-image` CSS general ni gradientes.
- **CSS:** libcss resuelve selectores y cascada, pero el layout sólo mapea
  color, tipografía, alineación, whitespace, `display:none` y
  `visibility`. Márgenes, padding, bordes, backgrounds, floats, flex/grid y
  posicionamiento todavía no se aplican. `@import` no se sigue.
- **Cookies:** jar de sesión en RAM, sin `HttpOnly`, `Secure` ni `SameSite`.
- **Pestañas:** máximo cuatro, cache en RAM; no se restauran al reiniciar.
- **4:3:** es un viewport de 640 px centrado en la salida 480p, no un cambio
  de modo GS. En un TV 16:9 se ve con barras laterales.

</details>

## Documentación

| Tema | Documento |
|---|---|
| Arquitectura | [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) |
| Interfaz Hull | [`docs/HULL_UI.md`](docs/HULL_UI.md) |
| Red | [`docs/NETWORK.md`](docs/NETWORK.md) |
| Proxy JS | [`docs/PROXY.md`](docs/PROXY.md) |
| Pruebas | [`docs/TESTING.md`](docs/TESTING.md) |
| Fuentes | [`docs/FONTS.md`](docs/FONTS.md) |
| Plan y roadmap | [`docs/PLAN.md`](docs/PLAN.md) · [`docs/ROADMAP.md`](docs/ROADMAP.md) |
| Licencias | [`docs/LICENSING.md`](docs/LICENSING.md) · [`NOTICES.md`](NOTICES.md) |

## Créditos

- **Código:** MIT ([`LICENSE`](LICENSE)). Licencia en revisión si se absorbe
  código GPL de NetSurf; ver [`docs/LICENSING.md`](docs/LICENSING.md).
- **Iconos:** Font Awesome Free 6.x, CC BY 4.0.
- **Fuentes:** Noto Sans y Noto Sans Mono, OFL-1.1.
- **Emoji:** Noto Color Emoji, OFL-1.1.
- **Imágenes:** `stb_image`, dominio público / MIT.
- **Parser y estilos:** libhubbub, libcss 0.9.2, libparserutils 0.2.5 y
  libwapcaplet 0.4.3 de NetSurf 3.11, MIT.
- **IRX:** ps2sdk, Academic Free License 2.0.
- **Entrada USB y semántica de edición:** inspiradas en OptiCraft Heritage
  (MIT); no se copió el motor del juego.

## Licencia

[MIT](LICENSE) © 2026 S2M Browser contributors.

---

<p align="center"><sub>Hecho para una consola de 2000 con 32 MB de RAM.</sub></p>
