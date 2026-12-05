# Avisos de terceros

S2M Browser incluye tablas de bits generadas a partir de estos recursos.
No se distribuyen los archivos TTF originales.

## Font Awesome Free 6.x

- Iconos: CC BY 4.0, Fonticons, Inc.
- Fuentes: SIL OFL 1.1.
- Código: MIT.
- https://fontawesome.com/license/free
- Texto completo: `assets/FONT-AWESOME-LICENSE.txt`.

Iconos usados: back, forward, reload, home, search, star (solid y regular),
ellipsis, xmark, plus, globe, lock, grip, image, info, warning, chevrons,
bookmark, shield.

## Noto Sans / Noto Sans Mono

- Copyright Google.
- SIL Open Font License 1.1.
- https://fonts.google.com/noto
- Texto completo: `assets/OFL.txt`.

La fuente de página (8x16) y la fuente proporcional del hull son bitmaps
generados con Pillow a 13 px. La fuente UI incluye ASCII y Latin-1.

## stb_image

- Sean Barrett y colaboradores.
- Dominio público / licencia MIT.
- https://github.com/nothings/stb
- Archivo: `src/stb_image.h`.

Se usa para decodificar PNG, JPEG, GIF y BMP en el host y en la PS2.

## UC Browser

UC Browser Java 9.4.1 es propiedad de UC Mobile. S2M Browser no incluye ni
redistribuye su bytecode. El análisis de `docs/ucbrowser-java-941.md` es
clean-room: describe comportamiento observado y decisiones de diseño.

## ps2sdk (IRX de red)

S2M Browser embebe `ps2dev9.irx`, `netman.irx` y `smap.irx` generados desde
ps2sdk (ps2dev). Licencia Academic Free License 2.0.
Texto completo: `assets/PS2SDK-LICENSE.txt`.
https://github.com/ps2dev/ps2sdk

## OptiCraft Heritage

El diseño de entrada USB (carga de `usbd`/`ps2kbd`/`ps2mouse`, mapa HID,
repetición y degradación a pad) y la semántica del editor de texto están
inspirados en OptiCraft Heritage (MIT). No se copió el motor del juego ni
su UI. https://github.com/erluza/ocheritage

## NetSurf

- `libhubbub`, `libcss`, `libparserutils`, `libwapcaplet`: licencia MIT.
- Núcleo de NetSurf (layout, render, content handlers): GPLv2. **No
  importado** en este árbol todavía.
- La revisión de licencia del proyecto y las reglas para absorber código
  GPL están en `docs/LICENSING.md`.
