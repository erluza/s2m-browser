# Hull UI, pestañas, teclado virtual y aspecto

La barra superior define el hull oscuro propio de S2M Browser. El
layout base es 720x480 (16:9); en 4:3 se usa un viewport de 640 px
centrado. "Hull" es la denominación ficticia de la carcasa del
navegador: no imita la interfaz de ningún producto existente.

## Geometría

### 16:9 (720x480)

| Elemento | Rect |
|---|---|
| Franja de pestañas | 0, 0, 720, 28 |
| Pestaña | x = 8 + i*148, 6, 144, 22 (radio 8) |
| Favicon | x+6, 9 (16x16) |
| Título de pestaña | x+26, 9, máx. 96 px |
| Cerrar pestaña | x+126, 9 |
| Nueva pestaña (+) | 8 + n*148, 9 |
| Barra de herramientas | 0, 28, 720, 40 |
| Atrás / adelante / recargar | 12 / 40 / 68, y=40 |
| Omnibox | 96, 34, w-144, 28 (radio 14) |
| Icono de búsqueda/candado | 108, 42 |
| Texto de URL | 130, 40, máx. w-240 |
| Estrella | w-84, 42 |
| Menú | w-40, 42 |
| Escudo de proxy | w-108, 42 |
| Página | 0, 68, w, h-68 |

### 4:3 (640x480 dentro de 720x480)

- `g_content_w = 640`, `g_off_x = 40`.
- Todo el hull, la página y el VK se dibujan a 640 de ancho.
- Las columnas 0..39 y 680..719 del framebuffer quedan negras.
- El mouse resta `g_off_x` antes de hacer hit testing.
- El scrollbar y los campos usan `w = 640`; no se estiran.

## Colores

| Uso | Hex |
|---|---|
| Fondo de pestañas | `#202124` |
| Pestaña activa | `#35363A` |
| Toolbar | `#292A2D` |
| Píldora del omnibox | `#202124` |
| Borde | `#3C4043` |
| Texto | `#E8EAED` |
| Texto secundario | `#9AA0A6` |
| Deshabilitado | `#5F6368` |
| Azul de enlace/estado | `#8AB4F8` |
| Estrella activa | `#FDD663` |

El área de página usa el tema oscuro: fondo `#202124`, texto `#E8EAED`,
enlaces `#8AB4F8`.

## Iconos

`assets/icons.h` contiene 20 iconos de 16x16 en 1 bpp, generados desde
Font Awesome Free 6.x (CC BY 4.0). Se dibujan con `s2m_draw_icon`.

- `back`, `forward`, `reload`
- `search`, `lock`, `globe`
- `star` (sólida) y `star_outline` (regular)
- `menu`, `close`, `plus`
- `home`, `grip`, `image`, `info`, `warning`, `chevron_left/right`,
  `bookmark`, `shield`

## Tipografía

- **UI:** `assets/ui_font.h`, Noto Sans 13 px proporcional, 191 glifos
  Latin-1, 4 bits de alpha, regular y bold. `s2m_ui_text` avanza por
  ancho de glifo, recorta con puntos suspensivos y entiende tokens de
  emoji.
- **Página:** `assets/font8x16.h`, Noto Sans Mono 13 px en celdas 8x16,
  256 glifos Latin-1, 4 bits de alpha, regular y bold. El layout usa 8 px
  por carácter y 16 px de alto.
- **Emoji:** `assets/emoji16.h`, Noto Color Emoji 16x16, 76 code points.
  El texto guarda `0x1F <índice+1>`; render, layout y hull lo tratan como
  un glifo de 16x16.
- Las fuentes se regeneran con `tools/gen_fonts.py` y
  `tools/gen_emoji.py` (ver `docs/FONTS.md`).

## Pestañas

- Hasta cuatro pestañas. Cada `S2M_TabState` guarda URL, título, fuente,
  scroll, enlace seleccionado, historial y buffer HTML.
- Nueva: `+`, Ctrl+T; cierre: X de la pestaña, Ctrl+W; cambio: clic,
  Ctrl+Tab, Ctrl+Shift+Tab, L3/R3.
- La pestaña activa tiene fondo `#35363A`; las inactivas no tienen fondo.
- El título se recorta a 96 px; si está vacío se muestra "New Tab".
- El favicon es un globo; el cierre es una X a la derecha.
- Al cerrar la última pestaña se vuelve al index, sin salir de la app.

## Estados del hull

- `can_back` / `can_forward`: habilitan o atenúan las flechas.
- `loading`: pinta la recarga en azul (reservado; las páginas embebidas
  son instantáneas).
- `starred`: alterna estrella sólida amarilla / contorno.
- `link_url`: muestra la burbuja inferior izquierda, como Hull al pasar
  el mouse por un enlace.

## Omnibox editable

Cuando la omnibox tiene foco:

- borde azul y caret visible;
- texto editable con `S2M_TextInput` (cursor, selección, Ctrl+A/C/V/X,
  Home/End, Backspace/Delete);
- Enter o Cruz envía; Escape cancela;
- clic dentro del campo mueve el cursor;
- clic en la página o en otro control quita el foco;
- **siempre abre el teclado virtual**; con teclado USB se puede seguir
  escribiendo y el VK se puede cerrar con Escape o Select.

El foco se toma con clic, **L2** o **Ctrl+L**. Al enviar:

- `dominio.tld` se normaliza a `http://dominio.tld`;
- `dominio.tld:puerto` se normaliza a `http://dominio.tld:puerto`;
- `http://` navega;
- `https://` informa que necesita proxy;
- esquemas desconocidos se rechazan.

## Teclado virtual

Panel de 592x200 en la parte inferior (a 720 de ancho; a 640 se centra):

- barra de vista previa del campo activo en la parte superior, con caret;
- 4 filas x 11 columnas: números, QWERTY, ASDF, ZXCV;
- fila de acciones: Shift, Space, Del, Enter, Close;
- el D-pad recorre las 4 filas y también la fila de acciones (5 teclas);
- la tecla seleccionada se pinta azul;
- Shift alterna mayúsculas/minúsculas y se refleja en el panel.

Controles:

| Entrada | Acción |
|---|---|
| D-pad | mover fila/columna, incluida la fila de acciones |
| Cruz | escribir la tecla |
| Cuadrado | backspace |
| Triángulo | Enter (envía URL / guarda campo) |
| Círculo | cerrar |
| L1 | Shift |
| R1 | espacio |
| Select | abrir/cerrar |
| Start | cerrar |

Se abre al enfocar omnibox, Home URL o Proxy. El campo activo se ve en la
barra de vista previa aunque el panel tape la fila original.

## Mouse virtual

No hace falta un mouse USB para apuntar y clickear:

- mover el **stick izquierdo** (analógico) muestra un cursor y lo desplaza;
- **Cruz** hace click izquierdo en la posición del cursor;
- el click funciona en enlaces, hull, bookmarks, opciones, scrollbar y
  teclas del VK;
- **Círculo** sale del modo sin recargar ni cerrar nada;
- cualquier otro botón (D-pad, Select, etc.) sale del modo y ejecuta su
  acción normal;
- el cursor se dibuja con la misma flecha que el mouse USB y respeta el
  offset 4:3;
- el modo se calibra con el centro del stick al arrancar; se ignoran pads
  digitales sin sticks analógicos.


## Menú superior

El botón de tres puntos abre un menú de 11 acciones: New tab, Reload,
Bookmark this page, Home, Bookmarks, History, Settings, Proxy mode,
About, Close tab y Exit. Se dibuja debajo del toolbar, con el ítem
seleccionado resaltado.

- Mouse: clic en el ítem.
- D-pad: arriba/abajo y Cruz.
- Teclado: Ctrl+M, flechas, Enter, Escape.
- Al navegar o abrir opciones, el menú se cierra.

## Formularios y modales

- Los formularios GET navegan con query (incluidos hidden, select,
  checkbox/radio y el botón con nombre).
- El guestbook hace POST real (`application/x-www-form-urlencoded`).
- El resto de POST y los formularios con mensaje muestran un modal de
  demo; ningún control abre ya el modal genérico del guestbook.
- Reset restaura valores; los radios se desmarcan por grupo; el select
  cicla opciones.
- Los enlaces de imagen tienen hitbox propia.


- Los campos de formulario se dibujan como cajas con foco azul.
- Tab/R3/L3 recorren campos; Enter/Cruz activa el botón.
- Cada control tiene una acción: el guestbook envía POST; los demás
  submits GET navegan y los POST/mensaje muestran un modal de demo.
- El modal de memoria/error se cierra con D-pad, mouse real/virtual,
  Enter o clic.

## Cursor y FPS

- Mover el mouse o el stick izquierdo sólo actualiza la capa del cursor:
  restaura desde `g_base`, dibuja el cursor y reenvía el frame.
- No se vuelve a maquetar la página por mover el cursor.
- El hover de enlaces se muestra al detener el mouse (~0,2 s).

## Rueda con stick derecho

El stick analógico derecho funciona como rueda del mouse:

- en una página, arriba/abajo hacen scroll;
- en History/Bookmarks mueven la selección;
- en el start mueven la selección de bookmarks;
- se ignora con el menú o el VK abiertos;
- el centro se calibra al arrancar y se usa el eje de mayor desviación.

## Index y opciones

- El index nativo usa el logo, una pill de dirección y hasta cuatro
  bookmarks; se navega con D-pad/Cruz, teclado o mouse.
- Options se abre con **Select**, clic en el menú o **Ctrl+O**.
- Pestañas: Settings, Bookmarks, History, About. L1/R1 o Tab cambian.
- Settings expone toggles y campos editables; Bookmarks permite agregar,
  abrir y borrar; History abre y limpia; About muestra red, storage y
  conteos reales.
- La fila **Aspect** alterna 16:9 / 4:3 en caliente y persiste en
  `settings.ini`.

## Previsualizar sin PS2

```sh
./build/host/s2m-host --hull --select 0 --ppm hull.ppm corpus/index.html
./build/host/s2m-host --ui start --ppm start.ppm
./build/host/s2m-host --ui options --ppm options.ppm
./build/host/s2m-host --ui loading --ppm loading.ppm
```

`--select 0` elige el primer enlace para ver la burbuja y el recuadro de
foco. El PPM se convierte con `ffmpeg -i hull.ppm hull.png`.

## Límites deliberados del hull

- Cuatro pestañas, sin barra de título de sistema.
- Sin animaciones ni sombras; píxeles planos para GS.
- Sin edición de marcadores más allá de agregar/borrar.
- El fondo de página es oscuro por defecto para integrarse con el hull.
- El switch 4:3 es de viewport, no de modo de video.
