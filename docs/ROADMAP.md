# Hoja de ruta

Sin fechas: cada hito termina con un artefacto ejecutable y una medición.

## Hecho

- Motor HTML tolerante, CSS con libcss, tablas, listas, formularios, enlaces.
- Layout entero, tema claro/oscuro, imágenes PNG/JPEG/GIF/BMP.
- Fuentes Noto Sans/Mono con antialiasing de 4 bits, regular y bold.
- 76 emoji a color de Noto Color Emoji, tokens en texto y hull.
- Hull oscuro con pestañas reales, toolbar, omnibox, estrella y menú.
- Cuatro pestañas con URL, título, scroll, selección e historial propios.
- Pantalla de carga con progreso; pad inicializado antes de red/USB.
- Index nativo con bookmarks, campo de dirección y emoji.
- Omnibox editable con teclado, selección, Ctrl+A/C/V/X y atajos.
- Teclado virtual 4x11 en omnibox, Home URL y Proxy, con vista previa.
- Teclado y mouse USB (IRX embebidos, HID, repetición, cursor).
- Opciones reales persistidas: imágenes, tema, scrollbar, aspecto, red,
  start, home, proxy, historial y reset.
- Bookmarks e historial con UI, apertura, borrado y persistencia.
- 16:9 (720x480) y viewport 4:3 (640 centrado) con switch en caliente.
- HTTP/IPv4, DHCP, DNS con fallback, proxy, imágenes remotas y timeouts.
- Cookies de sesión y redirecciones 3xx con hasta cinco saltos.
- **Parser HTML5 con Hubbub (MIT, NetSurf):** implied tags, tablas,
  entidades, formato, etiquetas personalizadas y fallback legacy.
- **CSS real con libcss (MIT, NetSurf):** `<style>`, `<link>`, selectores,
  cascada, herencia, `!important` y media queries.
- Mapeo CSS: color, tipografía, alineación, whitespace, display/visibility.
- Mouse virtual con stick izquierdo y click con Cruz.
- Navegación del VK a la fila de acciones (Space/Del/Enter/Close).
- Menú superior con 10 acciones, navegable por mouse/D-pad/teclado.
- Rueda con stick derecho para scroll y listas.
- Proxy JS con Chromium headless y selftest.
- Host `s2m-host` con dump, PPM y previews de UI.
- ELF de PS2 con gsKit, pad, páginas embebidas y capturas F8.

## Siguiente

### Red y proxy

- HTTPS por CONNECT o proxy que termine TLS.
- Proxy JS alcanzable desde PCSX2 (VPS/IP pública/túnel).
- Medir: página local < 5 s, heap EE < 10 MB, sin bloquear el frame loop.
- Persistencia de cookies con expiración, si se justifica.

### Proxy S2M

- Modo `dl`: display list de runs posicionados, además del DOM.
- Cabecera de capacidades tipo `X-UCBrowser-Device`:
  `pi(720x480);mem(8M);img(0|1);js(0|1);enc(gzip)`.
- Soporte CONNECT/TLS.
- Caché de assets y límites de tamaño.

### Navegación

- Caché de páginas/pestañas en mass/mc.
- Más de cuatro pestañas con presupuesto de memoria.
- Manejo de `file://`, `data:` y `s2m://` ampliado.
- Restaurar pestañas al reiniciar.

### Motor

- CSS avanzado: márgenes, padding, bordes, backgrounds, floats, flex/grid,
  posicionamiento, `@import`, `@font-face`.
- Tablas con `colspan`/`rowspan` y anchos por columna.
- Port completo del layout de NetSurf (box model, floats, flex) — fuera
  del alcance actual; S2M mantiene su layout propio.
- UTF-8 completo, más emoji y atlas CJK opcional.
- Imágenes: JPEG progresivo, GIF animado (primer frame), presupuesto.
- Más familias tipográficas y tamaños.

### JS

- Sólo por proxy/display list en la consola.
- Opcional: JerryScript en sandbox para scripts de mejora, con heap de
  1 MB y OOM que mata el script, no la app.

## No objetivos

- Ser un navegador completo: sin WebGL, video, audio, fuentes web ni HTTP/2 en la consola.
- Paginar a disco: la arena fija y la degradación son la política.
- Copiar código de UC Browser.
