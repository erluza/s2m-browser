# Arquitectura

## Capas

```
host_main.c / ps2_main.c        plataforma, I/O, pad, GS
        |
chrome.c                        pestaña, toolbar, omnibox, iconos
        |
render.c                        framebuffer, texto, imágenes, tema
        |
layout.c                        bloques, inline, wrap, tablas, <img>
        |
html.c                          tokenizer, árbol, estilos, entidades
        |
arena.c                         arena, strings, UTF-8 -> Latin-1
```

El motor no depende de ps2sdk. `ps2_main.c` es la única capa que conoce
gsKit, libpad y la textura GS. `host_main.c` usa sockets POSIX y archivos.

## Flujo de una página

1. `s2m_html_parse` construye un árbol de nodos en la arena.
2. `s2m_load_images` recorre los `<img>`, pide bytes al loader de la
   plataforma y decodifica a ARGB en la arena.
3. `s2m_layout` recorre el árbol y produce:
   - `runs[]`: fragmentos de texto posicionados.
   - `links[]`: rectángulos de enlace fusionados por línea.
   - `rects[]`: reglas y cajas.
   - `images[]`: imágenes posicionadas y escaladas.
4. `s2m_render_theme` dibuja rects, imágenes y runs en un framebuffer
   ARGB.
5. `s2m_chrome_draw` dibuja la parte superior y la burbuja de enlace.

## Memoria (PS2)

| Uso | Tamaño |
|---|---|
| Arena de página | 6 MB |
| Framebuffer 640x448x32 | 1.15 MB |
| Buffer de página 640x380x32 | 0.97 MB |
| `S2M_Layout` (runs/links/imágenes) | ~0.35 MB |
| Textura GS | 1.15 MB de VRAM |
| Stack | 128 KB |
| Código + rodata | ~2 MB |

Total EE bien por debajo de 32 MB. La arena se resetea en cada navegación;
no hay `free` por nodo. Las imágenes también viven en la arena.

## Texto y layout

- Fuente de página: 8x16, 256 glifos (ASCII + Latin-1), dos pesos.
- Ancho fijo de 8 px por carácter; `line-height` 16.
- Wrap: se acumula ancho hasta el margen; se corta en el último espacio;
  si la palabra no entra, corte duro.
- Tamaños: `h1/h2` a 2x; el resto a 1x. Negrita/subrayado por estilo.
- Todo entero; no se usa `float` en layout.

## Imágenes

- `stb_image` decodifica PNG/JPEG/GIF/BMP a RGBA.
- `s2m_image_decode` convierte a ARGB y copia a la arena.
- Límites: 4096x4096, 2 MB de píxeles por imagen, 4 imágenes y 2 MB
  totales por página.
- Layout: se escala a lo ancho disponible y a un máximo de 240 px de alto.
  Si el ancho es >= 64 px, la imagen ocupa su propia línea.
- Render: escalado nearest-neighbor y mezcla alfa contra el fondo.

## PS2

- gsKit en modo NTSC 640x448, `GS_PSM_CT32`, sin doble buffer (4 MB de
  VRAM no alcanzan para dos framebuffers + textura cómodamente).
- El framebuffer lógico es `0xAARRGGBB`; antes de subirlo se intercambian
  R y B porque `GS_PSM_CT32` espera bytes RGBA.
- Se sube la textura con `gsKit_texture_send_inline`; `gsKit_texture_upload`
  se colgaba con este tamaño en la versión usada.
- Sin MMU/paging: la arena es fija. Si una página no entra, se degrada
  (sin imágenes, sin estilos) antes que paginar.
- El ELF carga `SIO2MAN`/`PADMAN` desde `rom0:` y usa `padRead`.
- El bucle usa `DelayThread(16000)`; `SleepThread()` sin evento dejaba el
  hilo dormido y el pad sin leer.

## Entrada y editor

- `ps2_input.c` carga `usbd.irx`, `ps2kbd.irx` y `ps2mouse.irx` embebidos
  y alineados; el teclado va en RAW y el mouse en diferencial.
- El mapa HID cubre letras, número, puntuación, Shift/Caps/Ctrl, edición,
  flechas y Home/End; la repetición es propia (400 ms/60 ms).
- El mouse acumula deltas, limita a 640x448 y entrega botones/rueda; el
  cursor se dibuja al final del frame.
- `textinput.c` es un editor compacto: buffer 512, cursor, ancla de
  selección, scroll horizontal, caret, Ctrl+A/C/V/X, clic para mover.
- Sin dispositivos, todo degrada a pad; no hay bloqueo de arranque.

## Opciones y persistencia

- `settings.c` maneja `settings.ini`, `bookmarks.txt` y `history.txt`.
- Bases: `mass:/S2M/`, `mc0:/S2M/`, `host:`; si ninguna escribe, queda
  en memoria y se avisa.
- `ui.c` dibuja carga, index y opciones; devuelve hitboxes para el mouse.
- `ps2_main.c` es la máquina de estados: START, BROWSER, OPTIONS y foco
  de omnibox; aplica cada setting a su ruta real.

## Red PS2

- Los IRX `ps2dev9`, `netman` y `smap` van embebidos en `src/ps2_irx.h`
  (38 KB, alineados a 64 bytes; sin alineación, `SifExecModuleBuffer` se
  cuelga).
- `s2m_ps2_net_init`: carga módulos, `NetManInit`, `ps2ipInit`, DHCP.
  No resetea el IOP, así que el pad y el GS siguen vivos.
- DNS: primero el del DHCP; si falla, se reintenta con 1.1.1.1.
- HTTP/1.1: `connect` no bloqueante con `select` de 5 s, lectura con
  `select` de 8 s, tope de 1 MB, `Content-Length` y `chunked`.
- La red arranca en la pantalla de carga; L2 solo enfoca la omnibox.
- Las imágenes remotas se piden con el mismo cliente; las locales siguen
  saliendo de hostfs/mass/mc.
- Sin TLS, cookies ni redirecciones en la consola.

## Host

- `s2m-host` acepta archivo o `http://`.
- Cliente HTTP/1.1: `Connection: close`, `Accept-Encoding: identity`,
  redirecciones (máx. 5), `Content-Length` y `chunked`.
- Sin cookies ni TLS; `https://` se rechaza con un mensaje que sugiere el
  proxy.
- Salida determinista: `layout.txt` (runs, links, rects, imágenes) y PPM.

## Pruebas

- `s2m-tests`: parser, entidades, wrap, URL join, decode de la imagen
  embebida.
- `s2m-host --dump`: verdad de regresión del layout.
- `s2m-host --chrome --ppm`: comparación visual sin emulador.
- PCSX2 + F8: captura nativa del GS.
- Entrada sintética: XTest con `KeyPress`, espera y `KeyRelease`; sin la
  espera, PCSX2 no ve la tecla.
