# Chrome UI

La barra superior imita el chrome oscuro de Chrome, adaptada a 640x448 y a
una sola pestaña. La referencia usada fue una captura de Chrome en modo
oscuro con la página de nueva pestaña.

## Geometría

| Elemento | Rect |
|---|---|
| Franja de pestañas | 0, 0, 640, 28 |
| Pestaña activa | 8, 6, 220, 22 (radio 8) |
| Favicon | 14, 9 (16x16) |
| Título de pestaña | 36, 9, máx. 156 px |
| Cerrar pestaña | 202, 9 |
| Nueva pestaña (+) | 236, 9 |
| Barra de herramientas | 0, 28, 640, 40 |
| Atrás / adelante / recargar | 12 / 40 / 68, y=40 |
| Omnibox | 96, 34, 496, 28 (radio 14) |
| Icono de búsqueda/candado | 108, 42 |
| Texto de URL | 130, 40, máx. 410 px |
| Estrella | 556, 42 |
| Menú | 600, 42 |
| Página | 0, 68, 640, 380 |
| Burbuja de enlace | x=8, y=alto-30, alto 22 |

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

## Tipografía UI

`assets/ui_font.h` contiene una fuente proporcional de 13 px generada desde
Noto Sans Regular y Bold, con ASCII y Latin-1. Se dibuja con `s2m_ui_text`,
que avanza por ancho de glifo y recorta con puntos suspensivos.

La página sigue usando la fuente monoespaciada 8x16.

## Estados

- `can_back` / `can_forward`: habilitan o atenúan las flechas.
- `loading`: pinta la recarga en azul (reservado; las páginas embebidas son
  instantáneas).
- `starred`: alterna estrella sólida amarilla / contorno.
- `link_url`: muestra la burbuja inferior izquierda, como Chrome al pasar
  el mouse por un enlace.

## Omnibox editable

Cuando la omnibox tiene foco:

- borde azul y caret visible;
- texto editable con `S2M_TextInput` (cursor, selección, Ctrl+A/C/V/X,
  Home/End, Backspace/Delete);
- Enter o Cruz envía; Escape cancela;
- clic dentro del campo mueve el cursor;
- clic en la página o en otro control quita el foco.

El foco se toma con clic, **L2** o **Ctrl+L**. Al enviar:

- `dominio.tld` se normaliza a `http://dominio.tld`;
- `http://` navega;
- `https://` informa que necesita proxy;
- esquemas desconocidos se rechazan.

## Index y opciones

- El index nativo usa el logo, una pill de dirección y hasta tres
  bookmarks; se navega con D-pad/Cruz, teclado o mouse.
- Options se abre con **Select**, clic en el menú o **Ctrl+O**.
- Pestañas: Settings, Bookmarks, History, About. L1/R1 o Tab cambian.
- Settings expone toggles y campos editables; Bookmarks permite agregar,
  abrir y borrar; History abre y limpia; About muestra red, storage y
  conteos reales.

## Previsualizar sin PS2

```sh
./build/host/s2m-host --chrome --select 0 --ppm chrome.ppm corpus/index.html
./build/host/s2m-host --ui start --ppm start.ppm
./build/host/s2m-host --ui options --ppm options.ppm
./build/host/s2m-host --ui loading --ppm loading.ppm
```

`--select 0` elige el primer enlace para ver la burbuja y el recuadro de
foco. El PPM se convierte con `ffmpeg -i chrome.ppm chrome.png`.

## Diferencias deliberadas con Chrome

- Una sola pestaña y sin barra de título de sistema.
- Sin edición de omnibox todavía; muestra la URL actual.
- Sin animaciones ni sombras; píxeles planos para 640x448 y GS.
- El cierre de pestaña y el `+` son decorativos por ahora.
- El fondo de página es oscuro por defecto para integrarse con el chrome.
