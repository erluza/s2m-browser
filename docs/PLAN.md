# Plan de ejecución

Sin fechas. Cada fase termina en un artefacto ejecutable y una prueba
concreta. El estado es el del repositorio, no una promesa.

## Fase 0 — Auditoría previa

| Fuente | Qué se absorbió | Qué no |
|---|---|---|
| `KM310/ps2browser` (MIT) | Idea de páginas de prueba; confirmación de que un cliente HTTP/parser simple entra en PS2 | Es un binario para **PS2 Linux Kit**, con renderer de terminal, parser de ~100 líneas y un "JS VM" que sólo imprime el script. No se integró código. |
| `OptiCraftHeritage` (MIT) | Contrato de entrada USB (`usbd`/`ps2kbd`/`ps2mouse` + HID), semántica de edición de `GuiTextField`, separación de opciones/persistencia | No se copió el motor de Minecraft ni su UI. |
| `uc_browser_java_160302.jar` | Diseño de referencia: texto primero, memoria acotada, hull de navegador | No se usó bytecode propietario. |

**Aceptación:** `docs/PS2BROWSER_AUDIT.md` y `docs/ucbrowser-java-941.md`.

## Fase 1 — Arranque y carga

- Pantalla de carga a 720x480, logo, barra de progreso y textos en inglés:
  "Starting pad", "Loading settings", "Starting USB input", "Starting
  network", "Preparing start page", "Rendering start page", "Ready".
- SIO2MAN/PADMAN y `padInit` se cargan **antes** de storage, USB y red.
  Así el pad queda disponible aunque una etapa posterior falle.
- Servicios reales antes del index: storage, entrada, red (DHCP/DNS),
  página inicial. Si la red falla, se entra en modo offline.

**Aceptación:** `docs/screenshot-ps2.png`; el ELF no entra al loop hasta
completar los pasos.

## Fase 2 — Index de arranque

- Página nativa con logo, título, campo de dirección y bookmarks.
- Los bookmarks se abren con pad, teclado o mouse.
- El título de pestaña y la URL del hull cambian con la página.
- El index embebido incluye emoji, tablas, listas y formulario.

**Aceptación:** `docs/screenshot-ps2.png`; abrir CERN y S2M index.

## Fase 3 — Entrada y teclado virtual

- IRX `usbd`, `ps2kbd`, `ps2mouse` embebidos y cargados con
  `SifExecModuleBuffer`.
- Teclado USB en modo RAW: letras, números, puntuación, Shift, Caps Lock,
  Ctrl, Backspace, Delete, flechas, Home/End y repetición.
- Mouse USB diferencial: cursor, movimiento, rueda y botones.
- Fallback total a pad si no hay teclado/mouse.
- Editor propio, fork conceptual de `GuiTextField`: cursor, selección,
  Ctrl+A/C/V/X, borrado, Home/End, clic para mover cursor y caret visible.
- **Teclado virtual** de 4x11 con Shift, Space, Del, Enter y Close:
  - se abre en omnibox, Home URL y Proxy;
  - Select lo abre/cierra;
  - D-pad mueve, Cruz escribe, Cuadrado borra, Triángulo envía, Círculo
    cierra, L1 cambia Shift, R1 inserta espacio;
  - una barra de vista previa muestra el campo activo y el cursor;
  - el D-pad llega a la fila de acciones (Shift/Space/Del/Enter/Close);
  - el teclado USB se enruta al mismo campo aunque el VK esté abierto.
- **Mouse virtual:** stick izquierdo mueve el cursor y Cruz hace click
  izquierdo; cualquier otro botón vuelve al control normal.

**Aceptación:** `docs/screenshot-vk.png` y `docs/screenshot-tabs.png`.
Probado en PCSX2: `example.com` escrito **sólo con el pad** en el VK y
Enter del VK cargó la página; también se editó Home URL y Proxy.

## Fase 4 — Omnibox funcional

- Foco con clic, L2 o Ctrl+L.
- Edición con teclado o VK; Enter/Cruz envía.
- Normalización: `dominio.tld` → `http://dominio.tld`;
  `dominio.tld:puerto` → `http://dominio.tld:puerto`;
  `https://` informa que necesita proxy; esquemas desconocidos se rechazan.
- Atajos: Ctrl+L/R/D/O/H/T/W, Ctrl+Tab, Ctrl+Shift+Tab.
- Escape cancela; clic en la página quita el foco.

**Aceptación:** captura de `example.com` tipeado y página cargada.

## Fase 5 — Pestañas reales

- Hasta cuatro pestañas con estado independiente: URL, título, fuente,
  scroll, enlace seleccionado, historial y buffer HTML.
- Nueva pestaña con `+`, Ctrl+T o desde el hull.
- Cierre con la X de la pestaña, Ctrl+W o la X del strip.
- Cambio con clic, Ctrl+Tab, Ctrl+Shift+Tab, L3/R3.
- El título de cada pestaña se actualiza con la página.
- La pestaña activa se dibuja con fondo más claro; las inactivas quedan
  con su propio título.

**Aceptación:** `docs/screenshot-tabs.png`; dos pestañas, una en
`example.com` y otra en el index, cierre con Ctrl+W y vuelta al estado
anterior.

## Fase 6 — Opciones reales

Todo lo que sigue persiste en `settings.ini`, `bookmarks.txt` y
`history.txt` (host, mc0 o mass; si no hay escritura, se avisa y queda en
memoria):

| Opción | Efecto real |
|---|---|
| Load images | `s2m_load_images` no se ejecuta; el layout usa el `alt` |
| Dark page | tema de página/index/opciones (`s2m_render_theme` y UI) |
| Show scrollbar | `s2m_render_set_scrollbar` |
| Aspect | 16:9 (720 px) o viewport 4:3 (640 px centrado) |
| Network on boot | salta o ejecuta DHCP en la pantalla de carga |
| Start page | index nativo, última URL o home |
| Home URL | Ctrl+H y modo de arranque "Home URL" |
| Proxy | `s2m_ps2_net_set_proxy`; el cliente manda URL absoluta al proxy |
| Clear history | borra historial de la sesión y el archivo |
| Reset settings | vuelve a defaults, borra cookies y conserva storage |

- **Bookmarks:** agregar la página actual, abrir, borrar con X o Cuadrado.
- **History:** abrir entradas, borrar todo.
- **About:** versión, red real, storage real, conteos.
- La estrella del hull refleja si la URL actual está guardada.

**Aceptación:** `docs/screenshot-options.png`; bookmarks/history en
`bookmarks.txt`/`history.txt`; reset limpia cookies.

## Fase 7 — Tipografías modernas, antialiasing y emoji

- Fuente de página Noto Sans Mono 13 px en celdas 8x16, 4 bits de alpha,
  regular y bold. 256 glifos (ASCII + Latin-1).
- Fuente de UI Noto Sans 13 px proporcional, 4 bits de alpha, regular y
  bold. 191 glifos.
- Emoji Noto Color Emoji 16x16, 76 code points, con alpha y color.
- Decodificador UTF-8 → Latin-1 que convierte emoji a tokens de dos bytes
  `0x1F <índice+1>`; layout, render y hull entienden el token.
- Generadores versionados en `tools/gen_fonts.py` y
  `tools/gen_emoji.py`; licencias OFL en `assets/OFL.txt`.

**Aceptación:** página S2M con emoji en el título y en el cuerpo; tab con
emoji; `docs/FONTS.md`.

## Fase 8 — 16:9 real y switch a 4:3

- Salida GS `DTV_480P` 720x480 no entrelazada, sin doble buffer.
- Viewport 16:9 de 720 px: hull, página y VK usan todo el ancho.
- Viewport 4:3 de 640 px centrado con barras negras de 40 px; layout,
  hull, VK, mouse y scrollbar se recalculan al ancho de 640.
- El setting `aspect` se guarda y se aplica al arrancar.
- No se cambia el modo GS a 640x480: el switch es de viewport, no de
  señal. Documentado como límite.

**Aceptación:** `docs/screenshot-43.png`; opciones en 4:3 con barras y
"Aspect 4:3", vuelta a 16:9 sin reiniciar.

## Fase 9 — Red PS2: cookies y redirecciones

- HTTP/1.1 sobre IPv4, DHCP, DNS (fallback 1.1.1.1).
- Timeout de conexión 5 s y lectura 8 s; tope de 1 MB.
- Imágenes remotas por el mismo cliente.
- Proxy HTTP opcional por setting.
- **Cookies:** `Set-Cookie` con `Domain`, `Path`, `Max-Age=0`; jar de 64
  entradas en RAM; `Cookie:` en las peticiones siguientes.
- **Redirecciones:** 301/302/303/307/308, `Location` absoluto o relativo,
  máximo cinco saltos; se libera el body anterior en cada salto.
- `s2m_ps2_net_clear_cookies()` para el reset de opciones.
- HTTPS/CONNECT: **pendiente**, camino del proxy.

**Aceptación:** `docs/screenshot-cookies.png`. Prueba real en PCSX2:
`http://httpbin.org/cookies/set?s2m=on` → 302 a `/cookies` → la página
devuelve `{"cookies":{"s2m":"on"}}`, demostrando redirect + Set-Cookie +
envío del cookie en la petición redirigida.

## Fase 10 — JS por proxy

- `proxy/s2m_proxy.py`: proxy HTTP forward que ejecuta la página en
  Chromium headless (`--dump-dom`), elimina `<script>` y devuelve el DOM.
- Assets (imágenes, CSS, fuentes) pasan sin ejecución.
- Selftest: `python3 proxy/s2m_proxy.py --selftest`.
- La PS2 lo usa como proxy HTTP normal; el proxy debe ser alcanzable.
- HTTPS/CONNECT no está implementado en el proxy actual.

**Aceptación:** selftest "Chromium executed JS"; documento
`docs/PROXY.md`. La prueba desde PCSX2 queda limitada por la NAT.

## Fase 11 — CSS real con NetSurf libcss

- Se auditó NetSurf 3.11: el **core es GPLv2** y no se copió; las
  bibliotecas `libcss`, `libparserutils` y `libwapcaplet` son **MIT** y
  se vendorizaron en `third_party/netsurf/`.
- `src/css.c` implementa el `css_select_handler` sobre `S2M_Node`:
  tag/clase/id/atributos, padre/hijos/hermanos, `:first-child`,
  `:nth-*`, `:link`, etc.
- Hojas: `<style>` embebido y `<link rel="stylesheet">` vía el mismo
  loader de imágenes (HTTP o archivo local en host).
- Cascada UA + autor, herencia, especificidad, `!important` y media
  queries de pantalla.
- Propiedades mapeadas: color, font-size (1x/2x), font-weight,
  font-style, text-decoration, text-align, white-space, display:none,
  visibility:hidden.
- El layout sigue siendo el de S2M; libcss decide estilos, no reemplaza
  el motor de bloques.

**Aceptación:** `docs/screenshot-css.png` (index en PS2 con h1 rojo
centrado y h2 amarillo), `corpus/css-test.html` y
`corpus/css-external.html`; tests de CSS en `s2m-tests`.

## Fase 12 — Parser HTML5 con Hubbub

- Se vendorizó `libhubbub` (MIT, NetSurf 3.11) y se generaron sus tablas
  de entidades y tipos de elemento.
- `src/html5.c` implementa el `hubbub_tree_handler` completo sobre
  `S2M_Node`: creación, append/insert/remove, clone profundo, reparent,
  parent/has_children, atributos, encoding y scripts.
- Se soportan implied tags, tablas con foster parenting, adoption agency,
  entidades HTML5, etiquetas personalizadas y comentarios/doctypes.
- El texto UTF-8 se convierte a Latin-1 + tokens de emoji; se capturan
  `<title>` y `<style>` del árbol final.
- Fallback automático al parser legacy si Hubbub falla o se superan
  20.000 nodos.
- Encoding: si Hubbub detecta un charset distinto, se resetea la arena y
  se reparsea una vez con el charset detectado.

**Aceptación:** `corpus/html5-test.html` con HTML mal cerrado, tabla y
entidades; test en `s2m-tests`; `docs/screenshot-html5.png`.

## Fase 13 — Barra superior completa y rueda con stick R

- Todos los controles de la barra tienen hitbox y acción: atrás,
  adelante, recargar, omnibox, pestañas, nueva, cerrar, estrella y menú.
- Menú real con 10 acciones, navegable con mouse, D-pad y teclado
  (Ctrl+M, flechas, Enter, Escape).
- El **stick derecho** funciona como rueda del mouse: scroll en páginas,
  selección en historial/bookmarks y bookmarks en start; ignora el menú
  y el VK.
- Se usa el eje dominante del stick derecho y se calibra el centro.

**Aceptación:** `docs/screenshot-menu.png`; scroll medido en PS2
(`g_scroll` pasó de 0 a 240 con pulsos del stick derecho).

## Fase 14 — Guestbook, formularios y anti-congelado

- Formularios reales en el layout: input text/password, textarea, button,
  checkbox/radio y select; hitboxes en `S2M_Layout.fields`.
- Edición por teclado USB, VK, Tab/R3/L3 y mouse real/virtual; los valores
  se sincronizan con `S2M_FormField`.
- Submit clickeable que muestra un modal de demo; **no se envía POST**.
- `body background` en mosaico; tablas con `bgcolor`, `width`, `border`,
  `cellspacing`, `cellpadding` y texto `on_light`.
- Presupuesto anti-freeze: 512 KB de HTML, 20.000 nodos, 4 imágenes de
  contenido y 64 etiquetas `<img>`; si se excede, modal de memoria y
  vuelta a la start page.
- Modal en inglés compatible con mouse real, mouse virtual, D-pad,
  Enter y click.

**Aceptación:** `docs/screenshot-guestbook.png`,
`docs/screenshot-guestbook-form.png`,
`docs/screenshot-guestbook-demo.png` y `docs/screenshot-memory.png`.

> Actualización 0.6.2: el guestbook dejó de mostrar el modal y ahora hace
> POST real. Ver Fase 16.

## Fase 15 — Controles HTTP y cursor independiente

Objetivo: que cualquier control de una página HTTP tenga una acción
definida y verificable, sin ambigüedad, y que el mouse no dependa de los
FPS de la página.

### Controles

- **Enlaces de texto:** hitbox desde los runs; URL relativa resuelta con
  `s2m_url_join`; Enter/Cruz abre el enlace seleccionado.
- **Enlaces de imagen:** `layout_img` emite un `S2M_Link` con el tamaño
  real de la imagen, no sólo el texto. Los placeholders `[alt]` también
  conservan el href.
- **Submit GET:** se juntan todos los controles exitosos del `<form>`
  (text, password, textarea, select, checkbox/radio marcados, hidden y
  el botón activado con nombre), se codifican como query y se navega.
- **Submit POST:** modal "Form demo"; el guestbook se exceptúa y hace
  POST real desde la Fase 16.
- **Formularios con mensaje/textarea:** no se envían; modal de demo.
- **Reset:** restaura valores iniciales, checks y opción seleccionada.
- **Botón simple:** no dispara submit; estado "This button has no action".
- **Select:** muestra el `selected` real y cicla opciones al activarlo.
- **Checkbox/radio:** toggle; los radios del mismo nombre y formulario se
  desmarcan entre sí.
- **Prioridad de clic:** campo de formulario > enlace > scrollbar; un
  clic fuera de un campo quita el foco.

### Mouse independiente del render

- `g_fb` contiene el frame actual; `g_base` guarda el frame sin cursor.
- Un movimiento de mouse restaura el área del cursor desde `g_base`,
  dibuja el cursor nuevo y reenvía el frame. No ejecuta layout, CSS ni
  texto.
- El hover de enlaces ya no marca `g_dirty`: se aplica tras 12 frames
  sin movimiento, para que el cursor nunca compita con un re-render.
- El movimiento del stick izquierdo usa el mismo camino (`cursor_update`)
  y no un `present()` completo.
- Los cambios reales de página (navegar, scroll, foco, modal) siguen
  haciendo un render completo.

### Aceptación

- `/lite` muestra 1996 por defecto; `Go` navega a
  `/get?url=nintendo.com&year=1996&scripts=false&decode=false` y carga la
  página de Nintendo. `Search Archives` navega a `/find?query=the`
  (si supera 512 KB, modal de página grande, nunca el modal de guestbook).
- `Search Oldavista` avisa que necesita HTTPS.
- Guestbook: POST real desde la Fase 16.
- PREV/NEXT del guestbook son enlaces clicables (imagen dentro de `<a>`).
- En el guestbook, mover el stick izquierdo desplaza el cursor sin
  re-renderizar la página; medición: ~130 px en 0,5 s frente a ~30 px
  antes del cambio.
- `s2m-tests` y ASAN sin errores; build PS2 sin warnings nuevos.

## Fase 16 — POST real, licencia y S2M Hull (0.6.2)

- **Guestbook con POST real:** `application/x-www-form-urlencoded`,
  `Content-Length`, cookies y redirecciones. El cuerpo se arma con
  `form_query_walk` (texto, textarea, select, check/radio, hidden y el
  botón con nombre). El resto de POST y los formularios con textarea
  siguen en modo demo.
- **Verificación por defecto sin emulador:** `s2m-tests`,
  `s2m-host --post` y `tests/post_echo.py`. PCSX2 queda como prueba
  manual opcional, no como requisito de aceptación.
- **Licencia en revisión:** se permite absorber NetSurf (MIT y GPL),
  parcial o totalmente. Si se incorpora código GPLv2, el binario
  combinado debe distribuirse bajo GPLv2+. Ver `docs/LICENSING.md`.
- **Renombre:** el módulo `chrome` pasa a `hull`, una denominación
  ficticia propia. Archivos, identificadores, flag `--hull` y documentos
  usan `hull`; no queda branding de Chrome en el código propio.
- **Mouse USB:** el código y los IRX se conservan, pero no es requisito
  de aceptación ni bloquea releases.

**Aceptación:** `./build/host/s2m-tests` pasa; `s2m-host --post` contra
`tests/post_echo.py` devuelve el cuerpo; `s2m.elf` compila.

## Fase 17 — Switch HTTP/HTTPS y proxy PS2 preconfigurado

- **Favorito por defecto:** `http://theoldnet.com/lite` en
  `s2m_profile_init()` y hasta cuatro bookmarks visibles en la Start page.
- **Módulo único de ruteo (`src/route.c` / `src/route.h`):**
  - `S2M_PROXY_OFF` (sólo HTTP directo), `S2M_PROXY_HTTPS` (default: HTTP
    directo + HTTPS vía proxy) y `S2M_PROXY_ALL` (todo por proxy).
  - Reemplaza los bloqueos dispersos de `https://` en `ps2_main.c`,
    `ps2_net.c`, `http.c` y `host_main.c`, e incluye carga de imágenes/CSS
    `https://` y saltos 3xx `http://` → `https://`.
- **Preconfiguración navegador ↔ proxy:**
  - Puerto TCP por defecto `8080` y beacon UDP `8081` para descubrir
    el proxy en LAN cuando `proxy=auto`. IP sin puerto asume `:8080`.
  - Cabeceras `X-S2M-Client` y `X-S2M-Caps` (`vw`, `html=512k`, `img=4`,
    `imgmax=64`, `fmt=png,jpg,gif,bmp`, `css=lite`).
  - Switch rápido en tiempo real: `Ctrl+P`, fila `Proxy mode` y botón
    `Find LAN proxy` en Options → Settings, más indicador en el Hull.
- **Proxy multiplataforma (`proxy/s2m_proxy.py`):**
  - Python 3 stdlib (cero dependencias obligatorias) con terminación TLS,
    `GET`/`POST`, `Cookie`/`Set-Cookie`, descompresión gzip/deflate, caché
    LRU, página local `http://<ip>:8080/`, destilado HTML/CSS para límites
    de PS2 (`<= 448 KB`, `<= 48` `<img>`, `<= 8` `<style>`, `<= 15 000`
    nodos), adaptación de imágenes (Pillow opcional: redimensión `720x240`
    y WebP/AVIF → JPEG/PNG), modo JS opcional (`--js off|auto|always`) y
    lanzadores `start_proxy_linux.sh` / `start_proxy_windows.bat`.

**Aceptación:** `python3 proxy/s2m_proxy.py --selftest` pasa (HTTP, HTTPS,
POST, destilado PS2, discovery UDP); `./build/host/s2m-tests` y ASAN
pasan; `s2m-host --proxy` carga HTTPS; `s2m.elf` compila limpio.

## Pendiente (sin ambigüedad)

1. **Prueba en hardware real PS2 + LAN:** validar autodescubrimiento UDP
   `8081` y navegación HTTPS en consola física y en Windows Defender
   Firewall.
2. **Proxy JS alcanzable desde PCSX2:** la NAT `Sockets` de PCSX2 no
   siempre enruta a la LAN del host (sí funciona en PS2 real en LAN o vía
   IP alcanzable).
3. **Mouse USB físico**: driver/cursor/botones/rueda implementados y
   conservados; no es requisito de aceptación ni bloquea releases.
4. **Persistencia en mass/mc real**: verificada en PCSX2 con hostfs;
   falta memory card/USB físico.
5. **Texto completo**: más allá de Latin-1 + 76 emoji; sin CJK ni fuentes
   web.
6. **CSS avanzado**: márgenes, padding, bordes, backgrounds, floats,
   flex/grid, posicionamiento, `@import`, `@font-face`.

## Evidencia de pruebas

| Prueba | Resultado |
|---|---|
| `./build/host/s2m-tests` | tests de parser, entidades, wrap, URL join e imagen |
| PCSX2 + F8 | capturas nativas del GS a 720x480 |
| VK con pad | `example.com` escrito y cargado sin teclado USB |
| Pestañas | Ctrl+T, Ctrl+L, carga, Ctrl+W; títulos independientes |
| Cookies/redirect | httpbin 302 + Set-Cookie + cookie enviada |
| 16:9 / 4:3 | switch en Options, barras laterales y layout 640 |
| Emoji | index embebido con 🎮 🚀 ❤ ⭐ y tab con emoji |
| VK fila de acciones | D-pad hasta Space/Enter; Cruz inserta/envía |
| Mouse virtual | stick izquierdo + Cruz, validado con gamepad SDL virtual |
| Proxy selftest | Chromium ejecutó JS y el DOM volvió por el proxy |
| CSS libcss | `<style>` y `<link>`; h1/h2/p con color, bold y centrado |
| CSS tests | `s2m-tests` valida selector de clase/id, inline y herencia |
| HTML5 Hubbub | implied tags, tabla, entidades, custom tags, CSS |
| Menú superior | 10 acciones; About abierto desde el menú en PS2 |
| Guestbook | fondo, tabla y 2 campos; POST real desde 0.6.2 |
| Anti-freeze | portada con 186 imágenes -> modal de memoria, sin cuelgue |
| Formularios GET | `/lite` Go -> `/get?...` y página de Nintendo |
| Enlaces de imagen | PREV/NEXT del guestbook clicables |
| Cursor | movimiento sin re-render; ~130 px en 0,5 s |
| Rueda stick R | scroll 0→240 y página desplazada en PS2 |

## Mapa de archivos

| Archivo | Rol |
|---|---|
| `src/ps2_main.c` | arranque, pestañas, vistas, eventos, URL, opciones |
| `src/ps2_input.c` | USB HID teclado/mouse, repetición, fallback |
| `src/textinput.c` | editor de texto (URL y campos de opciones) |
| `src/settings.c` | settings/bookmarks/history, persistencia |
| `src/ui.c` | carga, index, opciones, VK, cursor |
| `src/ps2_net.c` | DHCP, DNS, HTTP, proxy, cookies, redirects |
| `src/hull.c` | pestañas, toolbar, omnibox |
| `src/emoji.c` | tokens e imágenes de emoji |
| `src/render.c` | framebuffer, texto, tema |
| `proxy/s2m_proxy.py` | proxy JS con Chromium headless |
