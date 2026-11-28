# Hoja de ruta

Sin fechas: cada hito termina con un artefacto ejecutable y una medición.

## Hecho

- Motor HTML tolerante, CSS inline, tablas, listas, formularios, enlaces.
- Layout entero, fuente 8x16, tema claro/oscuro.
- Imágenes PNG/JPEG/GIF/BMP con alfa y escalado.
- Chrome oscuro con pestaña, toolbar, omnibox, estrella y menú.
- Historial atrás/adelante, recarga y marcador.
- Host `s2m-host` con dump y PPM.
- ELF de PS2 con gsKit, pad y páginas embebidas.

## Siguiente

### Red en PS2

- Integrar `ps2ip`/SMAP con el mismo contrato de `Ps2Network` de OptiCraft:
  init perezoso, mutex, IRX tolerantes y DHCP persistente.
- Cliente HTTP/1.1 con timeouts acotados, `Content-Length`, `chunked` y
  tope de bytes.
- Cargar páginas desde `http://` y desde el proxy.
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
