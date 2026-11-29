# Hoja de ruta

Sin fechas: cada hito termina con un artefacto ejecutable y una medición.

## Hecho

- Motor HTML tolerante, CSS inline, tablas, listas, formularios, enlaces.
- Layout entero, fuente 8x16, tema claro/oscuro.
- Imágenes PNG/JPEG/GIF/BMP con alfa y escalado.
- Chrome oscuro con pestaña, toolbar, omnibox, estrella y menú.
- Pantalla de carga con progreso y etapas en inglés.
- Index nativo con bookmarks y campo de dirección.
- Omnibox editable con teclado, selección, Ctrl+A/C/V/X y atajos.
- Teclado y mouse USB (IRX embebidos, HID, repetición, cursor).
- Opciones reales persistidas: imágenes, tema, scrollbar, red, start,
  home, proxy, historial y reset.
- Bookmarks e historial con UI, apertura, borrado y persistencia.
- Host `s2m-host` con dump, PPM y previews de UI.
- ELF de PS2 con gsKit, pad, páginas embebidas y HTTP sobre IPv4.
- DHCP, DNS con fallback 1.1.1.1, proxy HTTP, imágenes remotas y timeouts.

## Siguiente

### Red y proxy

- HTTPS por CONNECT o proxy que termina TLS.
- Redirecciones HTTP y cookies en PS2.
- Medir: página local < 5 s, heap EE < 10 MB, sin bloquear el frame loop.

### Proxy S2M

- Servidor Python stdlib, mismo modelo que `proxy/` de OptiCraft: CLI,
  selftest y logs.
- Modo `html`: limpia scripts/iframes, reescribe URLs y entrega HTML mínimo.
- Modo `dl`: ejecuta la página completa (incluido JS) y manda un display
  list de runs posicionados para 640x448.
- Cabecera de capacidades tipo `X-UCBrowser-Device`:
  `pi(640x448);mem(8M);img(0|1);js(0|1);enc(gzip)`.
- Sin TLS en la consola: el proxy termina TLS.

### Navegación

- Editar la omnibox con teclado USB o teclado en pantalla.
- Pestañas reales (`+` y cerrar), no decorativas.
- Bookmarcos, historial y caché persistentes en `mass:`/`mc0:`.
- Manejo de `file://`, `s2m://` y `data:`.

### Motor

- CSS de autor: `<style>`, selectores de clase/id y `@media`.
- Tablas con `colspan`/`rowspan` y anchos por columna.
- Más entidades y juegos de caracteres (GBK, UTF-8 completo).
- Fuente de página 8x16 con más cobertura o atlas CJK opcional.
- Imágenes: JPEG progresivo, GIF animado (primer frame), límites por
  presupuesto.

### JS

- Solo por proxy/display list en la consola.
- Opcional: JerryScript en sandbox para scripts de mejora, con heap de
  1 MB y OOM que mata el script, no la app.

## No objetivos

- Ser Chrome: sin WebGL, video, audio, fuentes web, HTTP/2 en la consola.
- Paginar a disco: la arena fija y la degradación son la política.
- Copiar código de UC Browser.
