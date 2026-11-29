#!/usr/bin/env python3
"""Generate the antialiased font atlases in assets/.

Requires Pillow and the Noto fonts (OFL-1.1):
  /usr/share/fonts/noto/NotoSansMono-{Regular,Bold}.ttf
  /usr/share/fonts/noto/NotoSans-{Regular,Bold}.ttf

Page glyphs are 8x16 cells with 4-bit alpha. UI glyphs are proportional
with a 16-row cell and a 13 px face.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
NOTO = Path("/usr/share/fonts/noto")


def pack4(img, width):
    rows = []
    for y in range(16):
        packed = []
        for x in range(0, width, 2):
            a = img.getpixel((x, y)) >> 4
            b = img.getpixel((x + 1, y)) >> 4
            packed.append((a << 4) | b)
        rows.append(packed)
    return rows


def page_font(path):
    font = ImageFont.truetype(str(path), 13)
    glyphs = []
    for cp in range(256):
        img = Image.new("L", (8, 16), 0)
        if 32 <= cp <= 126 or 160 <= cp <= 255:
            ImageDraw.Draw(img).text((0, 12), chr(cp), font=font, fill=255,
                                     anchor="ls")
        glyphs.append(pack4(img, 8))
    return glyphs


def ui_font(path):
    font = ImageFont.truetype(str(path), 13)
    chars = list(range(32, 127)) + list(range(160, 256))
    glyphs = []
    for cp in chars:
        adv = max(1, int(round(font.getlength(chr(cp)))))
        img = Image.new("L", (16, 16), 0)
        ImageDraw.Draw(img).text((0, 12), chr(cp), font=font, fill=255,
                                 anchor="ls")
        glyphs.append((adv, pack4(img, 16)))
    return chars, glyphs


def emit_page(name, glyphs, out):
    out.write(f"static const unsigned char {name}[256][16][8] = {{\n")
    for cp, rows in enumerate(glyphs):
        body = ",".join("{" + ",".join(f"0x{b:02x}" for b in row) + "}"
                        for row in rows)
        out.write(f"  {{{body}}}, /* {cp} */\n")
    out.write("};\n\n")


def emit_ui(name, chars, glyphs, out):
    out.write(f"static const S2M_UiGlyph {name}[{len(glyphs)}] = {{\n")
    for cp, (adv, rows) in zip(chars, glyphs):
        body = ",".join("{" + ",".join(f"0x{b:02x}" for b in row) + "}"
                        for row in rows)
        out.write(f"  {{{adv},{{{body}}}}}, /* {cp} */\n")
    out.write("};\n\n")


def main():
    page = {
        "regular": page_font(NOTO / "NotoSansMono-Regular.ttf"),
        "bold": page_font(NOTO / "NotoSansMono-Bold.ttf"),
    }
    chars, ui = ui_font(NOTO / "NotoSans-Regular.ttf")
    _, ui_bold = ui_font(NOTO / "NotoSans-Bold.ttf")

    with (ROOT / "assets/font8x16.h").open("w") as out:
        out.write("/* 4-bit antialiased Noto Sans Mono (OFL), 13px in 8x16. */\n"
                  "#pragma once\n\n")
        emit_page("s2m_font_regular", page["regular"], out)
        emit_page("s2m_font_bold", page["bold"], out)

    with (ROOT / "assets/ui_font.h").open("w") as out:
        out.write("/* 4-bit antialiased Noto Sans (OFL), 13px, baseline 12. */\n"
                  "#pragma once\n")
        out.write("typedef struct S2M_UiGlyph { unsigned char w; "
                  "unsigned char rows[16][8]; } S2M_UiGlyph;\n\n")
        emit_ui("s2m_ui_regular", chars, ui, out)
        emit_ui("s2m_ui_bold", chars, ui_bold, out)
    print("wrote assets/font8x16.h and assets/ui_font.h")


if __name__ == "__main__":
    main()
