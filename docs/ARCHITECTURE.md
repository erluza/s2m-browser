# Arquitectura

## Capas

```
host_main.c / ps2_main.c        plataforma, I/O, pestañas, GS
        |
hull.c / ui.c                 hull, index, opciones, VK, emoji
        |
render.c                        framebuffer, texto AA, imágenes, tema
        |
layout.c                        bloques, inline, wrap, tablas, <img>
        |
html5.c                         Hubbub (MIT): árbol HTML5 -> S2M_Node
html.c                          fallback legacy, defaults y entities
        |
css.c                           libcss (MIT): selectores y cascada
        |
arena.c                         arena, strings, UTF-8 -> Latin-1 + emoji
```

`third_party/netsurf/` contiene libhubbub, libcss 0.9.2,
libparserutils 0.2.5 y libwapcaplet 0.4.3 (MIT).

El motor no depende de ps2sdk. `ps2_main.c` es la única capa que conoce
gsKit, libpad, la textura GS y las pestañas. `host_main.c` usa sockets
POSIX y archivos.

## Flujo de una página

1. `s2m_html_parse` intenta Hubbub (`html5.c`); si falla, usa el parser
   legacy. El resultado es un árbol `S2M_Node` en la arena.
2. `s2m_load_images` recorre los `<img>`, pide bytes al loader de la
   plataforma y decodifica a ARGB en la arena.
3. `s2m_layout` recorre el árbol y produce:
   - `runs[]`: fragmentos de texto posicionados;
   - `links[]`: rectángulos de enlace fusionados por línea;
   - `rects[]`: reglas y cajas;
   - `images[]`: imágenes posicionadas y escaladas.
4. `s2m_render_theme` dibuja rects, imágenes y runs en un framebuffer
   ARGB.
5. `css.c` aplica las hojas UA y del autor y escribe `S2M_Style` por
   nodo antes del layout.
6. `s2m_hull_draw` dibuja la parte superior y la burbuja de enlace.
6. `ps2_main.c` compone hull + página + VK en `g_scene`, copia a
   `g_fb` (con offset 4:3 si corresponde) y sube la textura al GS.

## Parser HTML5

- `html5.c` implementa `hubbub_tree_handler`: crea nodos en la arena,
  mantiene enlaces parent/first/last/prev/next, clona subárboles y
  reasigna hijos.
- El texto UTF-8 se convierte a Latin-1 + tokens de emoji. Se conservan
  atributos y el nombre de etiquetas desconocidas.
- Se capturan `<style>` y `<title>` después del parseo; si Hubbub detecta
  un encoding distinto, se resetea la arena y se reparsea una vez.
- Límite: 20.000 nodos. Si se excede o falla, se usa el parser legacy.

## Memoria (PS2)

| Uso | Tamaño |
|---|---|
| Arena de página | 6 MB |
| Framebuffer 720x480x32 | 1.32 MiB |
| Buffer de escena 720x480x32 | 1.32 MiB |
| Buffer de página 720x412x32 | 1.13 MiB |
| `S2M_Layout` (runs/links/imágenes) | ~0.35 MB |
| Textura GS 720x480x32 | 1.32 MiB de VRAM |
| Arena del logo | 64 KB |
| Stack | 128 KB |
| Código + rodata (fuentes/emoji/libcss/Hubbub) | ~5 MB |
| BSS total del ELF | ~11 MB |

Total EE bien por debajo de 32 MB. La arena se resetea en cada navegación;
no hay `free` por nodo. Las imágenes también viven en la arena.

## Texto y layout

- Fuente de página: Noto Sans Mono 13 px en celdas 8x16, 256 glifos
  (ASCII + Latin-1), regular y bold, 4 bits de alpha.
- Ancho fijo de 8 px por carácter; `line-height` 16.
- Wrap: se acumula ancho hasta el margen; se corta en el último espacio;
  si la palabra no entra, corte duro. Los tokens de emoji avanzan 16 px.
- Tamaños: `h1/h2` a 2x; el resto a 1x. Negrita/subrayado por estilo.
- Todo entero; no se usa `float` en layout.
- Emoji: token de dos bytes `0x1F <índice+1>`; el render lo expande a 16x16
  con alpha y color. El índice apunta a `s2m_emoji_cp`/`s2m_emoji_px`.
- UI: Noto Sans 13 px proporcional, 191 glifos, mismo esquema de alpha.

## CSS

- `html.c` captura el texto crudo de cada `<style>` en
  `doc->css_blocks[]` y conserva los `<link rel=stylesheet>` como nodos.
- `css.c` crea una hoja UA estática, una hoja del autor con los bloques y
  los `<link>` (loader de imágenes), y un `css_select_ctx`.
- El handler consulta tag, clases, id, atributos, padre, hermanos,
  `:first-child`, `:nth-*` y `:link` sobre `S2M_Node`; los textos heredan
  el estilo del elemento padre.
- Se mapean color, font-size (>=19 px = 2x), font-weight, font-style,
  text-decoration, text-align, white-space, display:none y
  visibility:hidden. El resto de propiedades se parsea pero no se aplica.
- El atributo `style` se re-aplica al final para conservar su prioridad.
- libcss usa malloc de newlib; se destruyen hojas, contexto y resultados
  al terminar cada página.

## Formularios, fondos y tablas

- `s2m_collect_forms` recorre el árbol y crea `S2M_FormField` para inputs,
  textareas, botones y selects; el layout emite `S2M_FieldRect` con
  hitbox y una copia viva del valor.
- Los campos de texto se editan con `g_form_edit` (`S2M_TextInput`), se
  sincronizan cada frame y se dibujan en `render.c`; Tab/R3/L3 recorren.
- Submit: los formularios GET se convierten en una URL con todos los
  controles exitosos (incluidos hidden y el botón activado) y navegan
  con `s2m_url_join`. Los formularios POST envían el cuerpo con
  `application/x-www-form-urlencoded` (`s2m_ps2_http_post`). Los botones
  sin formulario o `type=button` no hacen nada (no hay JavaScript).
- Reset restaura los valores iniciales; los radios se agrupan por
  nombre y formulario; el select conserva la opción `selected` y cicla.
- Los enlaces de imagen emiten un `S2M_Link` con el tamaño de la imagen;
  `build_links` conserva esos hitboxes y agrega los de texto.
- `s2m_load_images` carga `body background` aparte y decodifica hasta
  4 MB; el renderer lo mosaiquea antes de tablas y texto.
- Las tablas leen `bgcolor`, `width`, `border`, `cellspacing` y
  `cellpadding`; emiten fill/border rects y activan `on_light` para que
  el texto sobre blanco sea negro.
- El presupuesto anti-freeze corta la carga antes de imágenes/red si hay
  más de 64 `<img>`, y limita HTML a 512 KB y 20.000 nodos.

## Cursor independiente del frame

- `g_fb` es el frame que se envía a la GS; `g_base` es una copia del
  frame sin cursor, guardada después del compose y del swap BGR.
- `cursor_update()` restaura el área del cursor anterior desde `g_base`,
  dibuja el cursor nuevo y reenvía el frame; no ejecuta layout ni texto.
- `present()` hace el compose completo, guarda `g_base`, dibuja el
  cursor y envía. Los cambios de página, scroll, foco y modales siguen
  usando este camino.
- El hover de enlaces se difiere 12 frames sin movimiento; así el mouse
  no compite con un render completo.

## Imágenes

- `stb_image` decodifica PNG/JPEG/GIF/BMP a RGBA.
- `s2m_image_decode` convierte a ARGB y copia a la arena.
- Límites: 4096x4096, 2 MB de píxeles por imagen, 4 imágenes y 2 MB
  totales por página.
- Layout: se escala a lo ancho disponible y a un máximo de 240 px de alto.
  Si el ancho es >= 64 px, la imagen ocupa su propia línea.
- Render: escalado nearest-neighbor y mezcla alfa contra el fondo.

## PS2 y video

- gsKit en `GS_MODE_DTV_480P`, 720x480, `GS_PSM_CT32`, no entrelazado,
  sin doble buffer (4 MB de VRAM no alcanzan para dos framebuffers +
  textura).
- El framebuffer lógico es `0xAARRGGBB`; antes de subirlo se intercambian
  R y B porque `GS_PSM_CT32` espera bytes RGBA.
- Se sube la textura con `gsKit_texture_send_inline`; `gsKit_texture_upload`
  se colgaba con este tamaño en la versión usada.
- El frame se cierra con `gsKit_vsync_nowait()`, no con
  `gsKit_sync_flip()`: en PCSX2 el wait bloqueante de VSync podía dejar el
  loop de UI esperando para siempre después de un redraw. El
  `DelayThread(16000)` del loop ya limita el ritmo.
- **16:9:** `g_content_w = 720`, `g_off_x = 0`.
- **4:3:** `g_content_w = 640`, `g_off_x = 40`; compose limpia `g_fb` a
  negro y copia la escena centrada. Es un viewport, no un cambio de modo
  GS.
- Sin MMU/paging: la arena es fija. Si una página no entra, se degrada
  (sin imágenes, sin estilos) antes que paginar.
- El ELF carga `SIO2MAN`/`PADMAN` y llama `padInit` **antes** de storage,
  USB y red; así el pad sobrevive si una etapa posterior falla.
- El bucle usa `DelayThread(16000)`.

## Pestañas

- `S2M_TabState[4]` guarda URL, título, `src`, scroll, selección, historial
  (`nav[32]`) y el buffer HTML remoto.
- `tab_save()` copia el estado activo; `tab_load()` lo restaura y
  re-renderiza desde el HTML cacheado.
- `tab_new()`, `tab_close()` y `tab_switch()` manejan el ciclo de vida.
- `release_remote()` libera el buffer remoto y limpia el puntero de la
  pestaña activa; `load_remote()` actualiza ambos punteros al mismo
  buffer para no dejar referencias colgantes si falla el parseo.
- El hull recibe `tab_titles[]`, `tab_count` y `tab_active` en
  `S2M_HullState`; el hit testing de la franja está en `hull_click`.

## Entrada y editor

- `ps2_input.c` carga `usbd.irx`, `ps2kbd.irx` y `ps2mouse.irx`
  embebidos y alineados; el teclado va en RAW y el mouse en diferencial.
- El mapa HID cubre letras, números, puntuación, Shift/Caps/Ctrl, edición,
  flechas y Home/End; la repetición es propia (400 ms/60 ms).
- El mouse acumula deltas, limita a 720x480 y entrega botones/rueda; el
  cursor se dibuja al final del frame. En 4:3 el hit testing resta
  `g_off_x`.
- `textinput.c` es un editor compacto: buffer 512, cursor, ancla de
  selección, scroll horizontal, caret, Ctrl+A/C/V/X, clic para mover.
- Teclado virtual en `ui.c`: 4x11 + acciones, barra de vista previa del
  campo activo, hitboxes y navegación por pad.
- Si el VK está visible y llega una tecla USB imprimible, `handle_key` la
  envía al mismo `S2M_TextInput`; Enter guarda/envía, Escape cierra.

## Opciones y persistencia

- `settings.c` maneja `settings.ini`, `bookmarks.txt` y `history.txt`.
- Bases, en orden: `host:`, `mc0:/S2M/`, `mass:/S2M/`.
  `host:` primero evita el cuelgue de `mass:` cuando no hay USB en PCSX2;
  en hardware real `host:` falla rápido y sigue memory card/USB.
- `ui.c` dibuja carga, index y opciones; devuelve hitboxes para el mouse.
- `ps2_main.c` es la máquina de estados: START, BROWSER, OPTIONS, foco de
  omnibox y VK; aplica cada setting a su ruta real.
- Reset vuelve a defaults y llama `s2m_ps2_net_clear_cookies()`.

## Barra superior, menú y rueda

- `hull.c` dibuja el menú (`menu_open`, `menu_sel`) y resalta el ítem.
- `ps2_main.c` tiene las acciones New tab/Reload/Bookmark/Home/
  Bookmarks/History/Settings/About/Close tab/Exit; se activan por mouse,
  D-pad o Enter, y Ctrl+M lo abre.
- `wheel_update` lee el eje dominante del stick derecho (`rjoy_h/v`),
  calibra el centro y aplica scroll/selección con repetición.
- En 4:3 los hitboxes usan `g_content_w`; el offset se aplica al cursor.

## Red PS2

- Los IRX `ps2dev9`, `netman` y `smap` van embebidos en `src/ps2_irx.h`
  (alineados a 64 bytes; sin alineación, `SifExecModuleBuffer` se cuelga).
- `s2m_ps2_net_init`: carga módulos, `NetManInit`, `ps2ipInit`, DHCP. No
  resetea el IOP, así que el pad y el GS siguen vivos.
- DNS: primero el del DHCP; si falla, se reintenta con 1.1.1.1.
- HTTP/1.1: `connect` no bloqueante con `select` de 5 s, lectura con
  `select` de 8 s, tope de 1 MB, `Content-Length` y `chunked`.
- Cookies: jar de 64 en RAM, dominio/path/nombre/valor, `Max-Age=0` borra.
- Redirecciones: 301/302/303/307/308, `Location` absoluto o relativo,
  máximo 5; se libera el body anterior.
- Proxy: URL absoluta en la request line.
- Las imágenes remotas se piden con el mismo cliente; las locales salen
  de hostfs/mass/mc.
- Sin TLS en la consola; `https://` se rechaza.
- CSS externo: el loader de imágenes resuelve `http://` o archivos
  locales; máximo 256 KB por página (sin límite de cantidad todavía).

## Host

- `s2m-host` acepta archivo o `http://`.
- Cliente HTTP/1.1: `Connection: close`, `Accept-Encoding: identity`,
  redirecciones (máx. 5), `Content-Length` y `chunked`.
- Sin cookies ni TLS en el cliente host; el camino PS2 es el que tiene
  cookies.
- Salida determinista: `layout.txt` (runs, links, rects, imágenes) y PPM.

## Pruebas

- `s2m-tests`: parser, entidades, wrap, URL join, decode de la imagen
  embebida.
- `s2m-host --dump`: verdad de regresión del layout.
- `s2m-host --hull --ppm`: comparación visual sin emulador.
- PCSX2 + F8: captura nativa del GS.
- Entrada sintética: XTest con `KeyPress`, espera de 150-200 ms y
  `KeyRelease`; sin la espera, PCSX2 no ve la tecla/pad.
- Pruebas de cookies/redirect con `httpbin.org`; VK sólo con pad; pestañas
  con Ctrl+T/Ctrl+W; switch 4:3 en Options.
