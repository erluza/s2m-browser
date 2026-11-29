# Tipografías y emoji

La PS2 no tiene rasterizador de fuentes vectoriales ni un intérprete de
shaping. S2M usa atlases de bits generados en el host y los compila en el
ELF. Todo el texto se dibuja con mezcla alfa; no hay fuentes 1 bpp.

## Fuentes

| Fuente | Archivo | Tamaño | Cobertura | Uso |
|---|---|---|---|---|
| Noto Sans Mono Regular | `assets/font8x16.h` | 8x16, 4-bit alpha | 256 glifos Latin-1 | página, `pre`, código |
| Noto Sans Mono Bold | `assets/font8x16.h` | 8x16, 4-bit alpha | 256 glifos Latin-1 | títulos/negrita de página |
| Noto Sans Regular | `assets/ui_font.h` | 13 px proporcional, 4-bit alpha | 191 glifos Latin-1 | chrome, index, opciones, VK |
| Noto Sans Bold | `assets/ui_font.h` | 13 px proporcional, 4-bit alpha | 191 glifos Latin-1 | títulos del chrome/UI |
| Noto Color Emoji | `assets/emoji16.h` | 16x16 ARGB | 76 code points | página, chrome, títulos |

La página usa una grilla fija de 8x16 para que el layout sea determinista
y barato. La UI es proporcional porque el chrome necesita títulos cortos y
botones.

## Antialiasing

Cada glifo de texto guarda 16 filas x 8 bytes (8x16) o 16 filas x 8 bytes
proporcional, con dos píxeles por byte en 4 bits. El render mezcla:

```
dst = (src * a + dst * (255 - a)) / 255
```

donde `a` es el nibble multiplicado por 17. Esto da 16 niveles de alpha y
evita el texto "quemado" del bitmap 1 bpp. El emoji usa su propio alpha de
8 bits y color ARGB.

## Emoji

`tools/gen_emoji.py` rasteriza 76 code points de Noto Color Emoji a 16x16.
El texto Latin-1 no puede representar esos code points, así que el
decodificador UTF-8 los convierte a un token de dos bytes:

```
0x1F <índice+1>
```

`índice` es la posición en `s2m_emoji_cp[]`. Layout, render, chrome y VK
avanzan 16 px por token y dibujan `s2m_emoji_px[índice]`. Los emoji
soportados incluyen caras, cohete, corazón, gamepad, pulgar, fuego,
estrella, bombilla, birra, laptop, disquete, música y teléfono.

Los code points fuera de Latin-1 y fuera de la lista se muestran como
`?`. No hay secuencias ZWJ, tonos de piel ni banderas.

## Regenerar

Requiere Pillow y las fuentes Noto instaladas en
`/usr/share/fonts/noto/`:

```sh
python3 tools/gen_fonts.py
python3 tools/gen_emoji.py
python3 tools/gen_pages.py
cmake --build build/host -j
```

Los archivos generados están versionados para que el build de PS2 no
dependa de Pillow ni de las fuentes del host. Si cambiás la lista de
emoji, actualizá también el índice si algún código usa tokens fijos.

## Licencias

- Noto Sans, Noto Sans Mono y Noto Color Emoji: SIL Open Font License
  1.1. El texto completo está en `assets/OFL.txt`.
- Los headers generados incluyen la atribución en el comentario de
  cabecera.
- Font Awesome Free 6.x (iconos): CC BY 4.0, ver
  `assets/FONT-AWESOME-LICENSE.txt`.

## Límites

- Sin fuentes web, sin `@font-face`, sin CJK.
- Sin hinting dependiente del tamaño: el atlas está rasterizado a 13 px
  (página) y se escala 2x para títulos; no hay tamaños intermedios.
- El texto de la página es Latin-1; los emoji son la única extensión
  Unicode.
