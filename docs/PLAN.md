# Plan de ejecución

Sin fechas. Cada fase termina en un artefacto ejecutable y una prueba
concreta. El estado es el del repositorio, no una promesa.

## Fase 0 — Auditoría previa

| Fuente | Qué se absorbió | Qué no |
|---|---|---|
| `KM310/ps2browser` (MIT) | Idea de páginas de prueba; confirmación de que un cliente HTTP/parser simple entra en PS2 | Es un binario para **PS2 Linux Kit**, con renderer de terminal, parser de ~100 líneas y un "JS VM" que solo imprime el script. No se integró código. |
| `OptiCraftHeritage` (MIT) | Contrato de entrada USB (`usbd`/`ps2kbd`/`ps2mouse` + HID), semántica de edición de `GuiTextField`, separación de opciones/persistencia | No se copió el motor de Minecraft ni su UI. |
| `uc_browser_java_160302.jar` | Diseño de referencia: texto primero, memoria acotada, chrome de navegador | No se usó bytecode propietario. |

**Aceptación:** `docs/PS2BROWSER_AUDIT.md` y `docs/ucbrowser-java-941.md`.

## Fase 1 — Arranque y carga

- Pantalla de carga a 640x448, logo, barra de progreso y textos en inglés:
  "Loading settings", "Starting USB input", "Starting network",
  "Preparing start page", "Rendering start page", "Ready".
- Servicios reales antes del index: storage, entrada USB, red (DHCP/DNS),
  página inicial.
- Si la red falla, se informa y se entra en modo offline.

**Aceptación:** captura `docs/screenshot-ps2.png`; el ELF no entra al loop
hasta completar los pasos.

## Fase 2 — Index de arranque

- Página nativa con logo, título, campo de dirección y bookmarks.
- Los bookmarks se pueden abrir con pad, teclado o mouse.
- El título de pestaña y la URL del chrome cambian con la página.

**Aceptación:** `docs/screenshot-ps2.png`; abrir CERN desde el index.

## Fase 3 — Entrada

- IRX `usbd`, `ps2kbd`, `ps2mouse` embebidos y cargados con
  `SifExecModuleBuffer`.
- Teclado USB en modo RAW: letras, números, puntuación, Shift, Caps Lock,
  Ctrl, Backspace, Delete, flechas, Home/End y repetición.
- Mouse USB en modo diferencial: cursor, movimiento, rueda y botones.
- Fallback total a pad si no hay teclado/mouse.
- Editor de texto propio, fork conceptual de `GuiTextField`: cursor,
  selección con Shift, Ctrl+A/C/V/X, borrado, Home/End, clic para mover
  cursor y caret visible.
- Verificado con PCSX2 QEMU USB Keyboard: se escribió `example.com` en la
  omnibox y se navegó con Enter.

**Aceptación:** `docs/screenshot-url.png`; tipeo y navegación reales.

## Fase 4 — Omnibox funcional

- Foco con clic, L2 o Ctrl+L.
- Edición con teclado; Enter o Cruz envía.
- Normalización: `dominio.tld` → `http://dominio.tld`; `https://` informa
  que necesita proxy; esquemas desconocidos se rechazan.
- Atajos: Ctrl+L (URL), Ctrl+R (recargar), Ctrl+D (bookmark),
  Ctrl+O (opciones), Ctrl+H (home).
- Escape cancela; clic en la página quita el foco.

**Aceptación:** captura de `example.com` tipeado y página cargada.

## Fase 5 — Opciones reales

Todo lo que sigue persiste en `settings.ini`, `bookmarks.txt` y
`history.txt` (mass, mc0 o hostfs; si no hay escritura, se avisa y queda en
memoria):

| Opción | Efecto real |
|---|---|
| Load images | `s2m_load_images` no se ejecuta; el layout usa el `alt` |
| Dark page | tema de página/index/opciones (`s2m_render_theme` y UI) |
| Show scrollbar | `s2m_render_set_scrollbar` |
| Network on boot | salta o ejecuta DHCP en la pantalla de carga |
| Start page | index nativo, última URL o home |
| Home URL | Ctrl+H y modo de arranque "Home URL" |
| Proxy | `s2m_ps2_net_set_proxy`; el cliente HTTP manda URL absoluta al proxy |
| Clear history | borra historial de la sesión y el archivo |
| Reset settings | vuelve a defaults, conserva storage |

- **Bookmarks:** agregar la página actual, abrir, borrar con X o Cuadrado.
- **History:** abrir entradas, borrar todo.
- **About:** versión, red real, storage real, conteos.
- La estrella del chrome refleja si la URL actual está guardada.

**Aceptación:** `docs/screenshot-options.png`; bookmarks/history en
`bookmarks.txt`/`history.txt`; estrella dorada en `example.com`.

## Fase 6 — Red PS2

- HTTP/1.1 sobre IPv4, DHCP, DNS (fallback 1.1.1.1).
- Timeout de conexión 5 s y lectura 8 s.
- Imágenes remotas por el mismo cliente.
- Proxy HTTP opcional por setting.
- HTTPS/CONNECT: **pendiente**, es el próximo hito.

**Aceptación:** `example.com` y `info.cern.ch` cargados en PCSX2
(`docs/screenshot-net.png`).

## Fase 7 — Lo que falta (sin ambigüedad)

1. **HTTPS por proxy**: CONNECT o proxy que termina TLS y entrega HTTP.
2. **Cookies/redirecciones** en PS2: hoy un 3xx se informa como error.
3. **Pestañas reales** y cierre/plus funcionales; hoy el `+` vuelve al
   index.
4. **Persistencia en mass/mc** verificada en hardware; en PCSX2 se usa
   hostfs.
5. **Mouse**: el driver y el cursor están implementados; falta la prueba
   física con un mouse USB.
6. **JS**: solo por proxy/display-list; no hay intérprete en la consola.

## Mapa de archivos

| Archivo | Rol |
|---|---|
| `src/ps2_main.c` | arranque, vistas, eventos, URL bar, opciones, red |
| `src/ps2_input.c` | USB HID teclado/mouse, repetición, fallback |
| `src/textinput.c` | editor de texto (URL y campos de opciones) |
| `src/settings.c` | settings/bookmarks/history, persistencia |
| `src/ui.c` | carga, index, opciones, cursor |
| `src/ps2_net.c` | DHCP, DNS, HTTP, proxy |
| `src/chrome.c` | pestaña, toolbar, omnibox |
