# S2M Browser

Navegador para PlayStation 2 con motor propio de texto e imágenes, red HTTP
con cookies y redirecciones, teclado/mouse USB, teclado virtual y una
interfaz S2M Hull. Licencia MIT (en revisión).

![S2M Browser en PCSX2 a 720x480](docs/screenshot-ps2.png)

Pestañas reales, títulos por página y cierre:

![Dos pestañas](docs/screenshot-tabs.png)

Teclado virtual con vista previa del campo activo:

![Teclado virtual](docs/screenshot-vk.png)

La fila de acciones (Space, Del, Enter, Close) también se recorre con el
D-pad; ya no queda inalcanzable:

![Fila de acciones del VK](docs/screenshot-vk-actions.png)

Mouse virtual con el stick izquierdo y Cruz como click:

![Mouse virtual](docs/screenshot-vm.png)

Opciones reales, incluido el cambio 16:9 / 4:3:

![Opciones](docs/screenshot-options.png)

Viewport 4:3 de 640 px centrado en la salida 480p:

![4:3](docs/screenshot-43.png)

Tipografías Noto con antialiasing y emoji a color:

![Emoji](docs/screenshot-emoji.png)

Cookies y redirecciones verificadas contra `httpbin.org`:

![Cookies y redirect](docs/screenshot-cookies.png)

Menú real de la barra superior:

![Menú](docs/screenshot-menu.png)

HTML5 tolerante con Hubbub (tablas, entidades y etiquetas sin cerrar):

![HTML5](docs/screenshot-html5.png)

Guestbook de The Old Net con fondo, tabla blanca y formulario real:

![Guestbook](docs/screenshot-guestbook.png)

Campos editables y botón clickeable (captura de 0.6.0; desde 0.6.2 el
submit del guestbook hace POST real):

![Formulario](docs/screenshot-guestbook-form.png)

La portada de The Old Net (186 imágenes) se frena de forma segura con
este modal en vez de congelar la consola:

![Memoria insuficiente](docs/screenshot-memory.png)

Los formularios GET de `/lite` navegan de verdad (el `Go` arma
`/get?url=...&year=...`). El guestbook hace **POST real**; los demás
formularios POST o con mensaje siguen en modo demo:

![Lite](docs/screenshot-lite.png)

![Resultado del Go](docs/screenshot-lite-result.png)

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

## Estado

- **PS2:** ELF independiente a 720x480 (16:9) con switch a un viewport 4:3
  de 640 px. Pantalla de carga, index nativo, HTML5 (Hubbub) y CSS real
  (libcss),
  imágenes, HTTP/1.1, cookies de sesión, redirecciones, cuatro pestañas,
  teclado virtual, fuentes Noto con antialiasing y emoji a color.
- **Host:** el mismo motor compila para Linux con preview de UI, dump de
  layout y PPM.
- **Red:** HTTP directo, DHCP, DNS, proxy HTTP, cookies y hasta cinco
  redirecciones. HTTPS/CONNECT sigue fuera de la consola.
- **JS:** no hay intérprete en la PS2. `proxy/s2m_proxy.py` ejecuta la
  página en Chromium headless y entrega el DOM ya resuelto; la consola
  sólo parsea y dibuja.

No es un port de UC Browser: UC es propietario y no se usó su bytecode.
El diseño se informó con `docs/ucbrowser-java-941.md` y
`docs/PS2BROWSER_AUDIT.md`.

## Arranque

1. Pantalla de carga con progreso y textos en inglés.
2. Se cargan `settings.ini`, bookmarks e historial.
3. Se inicializan pad, teclado y mouse USB.
4. Se levanta la red (DHCP + DNS) si `Network on boot` está activo.
5. Se prepara el index y se entra al navegador.

## Características

### Motor y render

- **Parser HTML5 con Hubbub (MIT, de NetSurf):** árbol HTML5 real,
  etiquetas implícitas, tablas con foster parenting, adopción de
  formato, entidades HTML5 y etiquetas personalizadas. Fallback al
  parser legacy si Hubbub no puede parsear.
- Párrafos, títulos, listas, tablas, `pre`, `blockquote`, enlaces,
  formularios, imágenes y entidades.
- **CSS real con libcss (MIT, de NetSurf):** `<style>` y
  `<link rel="stylesheet">`, selectores de tipo/clase/id/atributo,
  descendiente/hijo/hermanos, `:first-child`, `:nth-*`, cascada,
  especificidad, herencia, `!important` y media queries de pantalla.
- **Formularios HTML:** input text/password, textarea, botones,
  checkbox/radio y select; valores editables con teclado USB, teclado
  virtual o D-pad. Los formularios GET (buscadores, `Go`, selects) se
  envían como navegación normal, incluidos los campos ocultos. El
  guestbook de The Old Net hace **POST real** con
  `application/x-www-form-urlencoded`; los demás formularios POST y los
  que tienen un mensaje/textarea muestran un modal de demo y **no se
  envían**. Submit, reset y botones simples se distinguen; reset
  restaura los valores iniciales y los radios respetan su grupo.
- **Fondos y tablas:** `body background` con mosaico, `bgcolor`,
  `width`, `border`, `cellspacing`, `cellpadding`, tabla centrada y
  texto oscuro sobre cajas claras.
- **Anti-congelado:** límite de 512 KB por página, 20.000 nodos, 4
  imágenes de contenido y 64 etiquetas `<img>`; si el sitio excede el
  presupuesto, muestra un modal en inglés y vuelve a la start page.
- **Enlaces:** texto e imágenes dentro de `<a>` tienen hitbox propia;
  también los placeholders `[alt]` cuando la imagen no carga. Los
  enlaces relativos se resuelven contra la URL actual.
- **Mouse independiente del render:** el cursor vive en una capa
  aparte; moverlo sólo recompone el cursor y reenvía el frame, sin
  volver a maquetar la página. El hover de enlaces se difiere hasta que
  el mouse se detiene.
- **Modal de error/demo:** compatible con mouse real, mouse virtual y
  D-pad; se cierra con X/Enter, clic o cualquier botón del pad.
- Propiedades CSS aplicadas: color, font-size (escala 1x/2x),
  font-weight, font-style, text-decoration, text-align, white-space,
  `display:none` y `visibility:hidden`.
- Layout entero: wrap por palabras, corte duro, alineación, listas,
  tablas y formularios.
- Imágenes PNG/JPEG/GIF/BMP con alfa y escalado (`stb_image`).
- Fuente de página Noto Sans Mono 8x16 con **antialiasing de 4 bits**,
  regular y bold.
- Fuente de UI Noto Sans proporcional de 13 px, regular y bold, también
  antialiased.
- **76 emoji a color** de Noto Color Emoji, 16x16, con tokens de dos
  bytes (`0x1F`, índice+1) en el texto Latin-1.
- Tema claro/oscuro, scrollbar y selección de enlaces.

Ejemplo de CSS aplicado en la PS2 (h1 rojo centrado, h2 amarillo,
párrafo azul en negrita):

![CSS con libcss](docs/screenshot-css.png)

### Hull (interfaz) y navegación

- Hull oscuro: franja de pestañas, toolbar, omnibox, estrella, menú,
  iconos Font Awesome y burbuja de enlace.
- Todos los controles de la barra superior responden: atrás, adelante,
  recargar, omnibox, pestañas, nueva pestaña, cerrar pestaña, estrella y
  menú. El menú tiene New tab/Reload/Bookmark/Home/Bookmarks/History/
  Settings/About/Close tab/Exit y se navega con mouse, D-pad o teclado.
- Hasta **cuatro pestañas** con título, URL, scroll, selección e historial
  propios. Nueva, cerrar y cambiar sin perder la página.
- Omnibox editable: cursor, selección, Ctrl+A/C/V/X, Home/End, clic para
  mover el cursor.
- Normalización: `dominio.tld` y `dominio.tld:puerto` se convierten en
  `http://...`; `https://` avisa que necesita el proxy.
- Index nativo con logo, campo de dirección y bookmarks; la página S2M
  incluye emoji y prueba tablas, listas y formularios.

### Teclado virtual

- Teclado en pantalla de 4 filas x 11 columnas más Shift, Space, Del,
  Enter y Close.
- Se abre al enfocar **cualquier** campo de texto: omnibox, Home URL y
  Proxy. **Select** lo abre/cierra manualmente.
- Navegación con D-pad, Cruz para escribir, Cuadrado para borrar,
  Triángulo para Enter, Círculo para cerrar, L1 para Shift y R1 para
  espacio.
- Vista previa del campo activo dentro del panel, para que el texto no
  quede oculto detrás del teclado.
- El D-pad recorre también la fila de acciones (Shift, Space, Del, Enter,
  Close); no hace falta mouse para llegar al espacio ni al Enter.
- Si hay teclado USB, las teclas se enrutan al mismo campo aunque el
  teclado virtual esté abierto.
- Mouse virtual opcional: el stick izquierdo mueve un cursor y **Cruz**
  hace click izquierdo, sin mouse USB. Círculo sale del modo; cualquier
  otro botón sale y conserva su acción normal.

### Opciones y datos

- Opciones reales: imágenes, tema oscuro, scrollbar, **aspecto 16:9/4:3**,
  red al arrancar, modo de inicio, Home URL, proxy, limpiar historial y
  reset (que también borra cookies).
- Bookmarks con estrella, alta/baja, apertura y persistencia.
- Historial de navegación con apertura y borrado.
- Persistencia en `settings.ini`, `bookmarks.txt` y `history.txt`.
- Cookies de sesión en RAM (máx. 64), con dominio, path y `Max-Age=0`
  para borrar. No se persisten entre reinicios.

### Red

- HTTP/1.1 sobre IPv4, DHCP, DNS con fallback `1.1.1.1`.
- `Content-Length`, `Transfer-Encoding: chunked`, timeouts y tope de 1 MB.
- **Cookies:** `Set-Cookie` se guarda y se envía como `Cookie:` en las
  peticiones siguientes.
- **Redirecciones:** 301/302/303/307/308, hasta cinco saltos, con
  `Location` absoluto o relativo.
- Proxy HTTP opcional (`host:port`) con URL absoluta en la request line.

### JS por proxy

- `proxy/s2m_proxy.py` usa Chromium headless (`--dump-dom`) para ejecutar
  JavaScript, quitar `<script>` y devolver el DOM final.
- Los assets (imágenes, CSS, fuentes) pasan sin ejecución.
- Selftest incluido: `python3 proxy/s2m_proxy.py --selftest`.
- El proxy debe ser alcanzable desde la PS2; la NAT de PCSX2 no siempre
  enruta a la LAN del host. Ver `docs/PROXY.md`.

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
| Ctrl+H | Home |
| Ctrl+T / Ctrl+W | Nueva pestaña / cerrar pestaña |
| Ctrl+M | Abrir/cerrar el menú superior |
| Ctrl+Tab / Ctrl+Shift+Tab | Siguiente / anterior pestaña |
| Mouse | Clic en hull, enlaces, bookmarks, opciones; rueda = scroll |
| Stick izquierdo | Mueve el cursor virtual; Cruz = click izquierdo |
| Stick derecho | Rueda del mouse: scroll arriba/abajo (también mueve selección en start) |
| Tab / R3 | Siguiente campo de formulario; Shift+Tab / L3 anterior |
| Enter / Cruz en botón | GET: navega; guestbook: POST real; otro POST/mensaje: modal demo |
| Otro botón (con cursor virtual) | Sale del mouse virtual y ejecuta su acción normal |

En PCSX2, para teclado/mouse USB: `[USB1] Type = hidkbd`,
`[USB2] Type = hidmouse`. El pad por defecto usa un gamepad SDL; para
probar con teclado se mapea `[Pad1]` a teclas. Las teclas sintéticas con
XTest deben mantenerse presionadas unos 150-200 ms: PCSX2 no ve un
`KeyPress`/`KeyRelease` instantáneo.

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
./build/host/s2m-host --hull --ppm page.ppm corpus/index.html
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

Genera `s2m.elf` (~11 MB con símbolos; ~1.6 MB stripped). Los IRX de red, teclado y mouse
van embebidos; no hacen falta archivos externos.

### Regenerar fuentes y páginas

Los atlases están versionados en `assets/` y `src/demo_pages.h`. Para
regenerarlos hacen falta Pillow y las fuentes Noto del sistema:

```sh
python3 tools/gen_fonts.py
python3 tools/gen_emoji.py
python3 tools/gen_pages.py
```

Detalles y licencias: `docs/FONTS.md`.

## Persistencia

Se intenta, en orden:

1. `host:settings.ini` (PCSX2/ps2link)
2. `mc0:/S2M/settings.ini`
3. `mass:/S2M/settings.ini`

En PCSX2 con hostfs se escribe en el directorio de trabajo del emulador.
En hardware real, si no hay host:, cae a memory card y después a USB. Si
ninguno es escribible, la app avisa y mantiene los cambios en memoria.

## Estructura

```
src/ps2_main.c      arranque, pestañas, vistas, eventos, URL, opciones
src/ps2_input.c     USB HID teclado/mouse
src/textinput.c     editor de texto
src/settings.c      settings, bookmarks, history, persistencia
src/ui.c            carga, index, opciones, VK, cursor
src/ps2_net.c       DHCP, DNS, HTTP, proxy, cookies, redirects
src/hull.c          pestañas, toolbar, omnibox
src/emoji.c         tabla de emoji y tokens
src/css.c           adaptador libcss -> S2M_Style
src/html.c          parser legacy, captura de <style> y defaults
src/html5.c         HTML5 con Hubbub -> S2M_Node
src/layout.c        layout, imágenes, tablas
src/render.c        framebuffer, texto, tema
third_party/netsurf libcss/libparserutils/libwapcaplet/libhubbub (MIT)
proxy/s2m_proxy.py  proxy JS con Chromium headless
```

## Límites actuales

- **HTTPS/CONNECT:** no implementado en la consola. El proxy actual sólo
  maneja HTTP; para HTTPS hace falta un proxy que termine TLS.
- **JS:** sólo por proxy. No hay intérprete en la PS2.
- **Proxy en PCSX2:** la NAT `Sockets` no siempre puede alcanzar la LAN
  del host; probar con un VPS o una IP alcanzable.
- **Mouse USB:** driver, cursor, botones y rueda implementados; la prueba
  física con un mouse USB sigue pendiente. No se valida acá como hecho.
- **Texto:** la salida de Hubbub es UTF-8, pero el render S2M sigue en
  Latin-1 más 76 emoji; otros code points se muestran como `?`. Sin
  fuentes web ni CJK.
- **HTML5:** Hubbub construye el árbol; no hay scripts ni sandbox de
  DOM. Límite de 20.000 nodos por página.
- **Formularios:** los GET se envían como URL (incluidos hidden,
  checkbox, radio y select). El guestbook hace POST real; el resto de
  los POST y los formularios con textarea quedan en modo demo. No hay
  file upload ni validación de campos.
- **Fondos:** sólo `body background` y colores de tabla; no hay
  `background-image` CSS general ni gradientes.
- **CSS:** libcss resuelve selectores y cascada, pero el layout sólo
  mapea color, tipografía, alineación, whitespace, display:none y
  visibility. Márgenes, padding, bordes, backgrounds, floats, flex/grid
  y posicionamiento todavía no se aplican. `@import` no se sigue.
- **Cookies:** jar de sesión en RAM, sin expiración, `HttpOnly`, `Secure`
  ni `SameSite`. Se borran al reiniciar o con Reset.
- **Pestañas:** máximo cuatro, cache en RAM; no se restauran al reiniciar.
- **4:3:** es un viewport de 640 px centrado en la salida 480p, no un
  cambio de modo GS. En un TV 16:9 se ve con barras laterales.
- **Persistencia en mass/mc:** verificada en PCSX2 con hostfs; falta
  probarla en hardware con memory card/USB real.

## Créditos

- Código: MIT (`LICENSE`), con revisión de licencia en curso. Si se
  absorbe código GPL de NetSurf, el binario combinado deberá cumplir
  GPLv2+. Ver `docs/LICENSING.md`.
- Iconos: Font Awesome Free 6.x, CC BY 4.0
  (`assets/FONT-AWESOME-LICENSE.txt`).
- Fuentes UI/página: Noto Sans y Noto Sans Mono, OFL-1.1
  (`assets/OFL.txt`).
- Emoji: Noto Color Emoji, OFL-1.1.
- Imágenes: `stb_image`, dominio público/MIT.
- Parser/estilos: libhubbub, libcss 0.9.2, libparserutils 0.2.5 y
  libwapcaplet 0.4.3 de NetSurf 3.11, licencia MIT. Ver
  `third_party/netsurf/` y `docs/NETSURF.md`.
- IRX de red/input: ps2sdk, Academic Free License 2.0
  (`assets/PS2SDK-LICENSE.txt`).
- Entrada USB y semántica de edición inspiradas en OptiCraft Heritage
  (MIT). No se copió el motor del juego.
- Análisis de referencia: `docs/ucbrowser-java-941.md`.

Plan detallado y estado: `docs/PLAN.md`. Red: `docs/NETWORK.md`. Hull,
teclado virtual y aspecto: `docs/HULL_UI.md`. Proxy: `docs/PROXY.md`.
Fuentes: `docs/FONTS.md`. CSS/NetSurf: `docs/NETSURF.md`. Pruebas:
`docs/TESTING.md`.
