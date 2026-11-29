#!/usr/bin/env python3
"""Generate assets/emoji16.h from Noto Color Emoji (OFL-1.1).

The browser stores emoji as a two-byte token 0x1F <index+1>; index N maps
to s2m_emoji_cp[N]. Glyphs are 16x16 straight-alpha ARGB values.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT = Path("/usr/share/fonts/noto/NotoColorEmoji.ttf")

CODEPOINTS = [
    0x1F600, 0x1F603, 0x1F604, 0x1F601, 0x1F606, 0x1F605, 0x1F602, 0x1F923,
    0x1F60A, 0x1F607, 0x1F642, 0x1F643, 0x1F609, 0x1F60C, 0x1F60D, 0x1F970,
    0x1F618, 0x1F617, 0x1F619, 0x1F61A, 0x1F60B, 0x1F61B, 0x1F61D, 0x1F61C,
    0x1F92A, 0x1F928, 0x1F9D0, 0x1F913, 0x1F60E, 0x1F929, 0x1F973, 0x1F60F,
    0x1F612, 0x1F61E, 0x1F614, 0x1F61F, 0x1F615, 0x1F641, 0x2639, 0x1F623,
    0x1F616, 0x1F62B, 0x1F629, 0x1F97A, 0x1F622, 0x1F62D, 0x1F624, 0x1F620,
    0x1F621, 0x1F92C, 0x1F92F, 0x1F631, 0x1F975, 0x1F976, 0x1F630, 0x1F628,
    0x1F627, 0x1F613, 0x1F917, 0x1F914, 0x1F92D, 0x1F92B, 0x1F925, 0x1F610,
    0x1F680, 0x2764, 0x1F3AE, 0x1F44D, 0x1F525, 0x2B50, 0x1F4A1, 0x1F389,
    0x1F4BB, 0x1F4BE, 0x1F3B5, 0x1F4F1,
]


def render(cp):
    font = ImageFont.truetype(str(FONT), 109)
    img = Image.new("RGBA", (120, 120), (0, 0, 0, 0))
    ImageDraw.Draw(img).text((0, 0), chr(cp), font=font, embedded_color=True)
    img = img.resize((16, 16), Image.LANCZOS)
    px = img.load()
    vals = []
    for y in range(16):
        for x in range(16):
            r, g, b, a = px[x, y]
            vals.append((a << 24) | (r << 16) | (g << 8) | b)
    return vals


def main():
    out = ["/* Generated from Noto Color Emoji (OFL-1.1), 16x16. */",
           "#pragma once", "",
           f"#define S2M_EMOJI_COUNT {len(CODEPOINTS)}",
           "static const unsigned int s2m_emoji_cp[S2M_EMOJI_COUNT] = {",
           "    " + ",".join(f"0x{c:04X}" for c in CODEPOINTS),
           "};",
           "static const unsigned int s2m_emoji_px[S2M_EMOJI_COUNT][256] = {"]
    for cp in CODEPOINTS:
        vals = render(cp)
        rows = []
        for i in range(0, 256, 8):
            rows.append("    " + ",".join(f"0x{v:08x}" for v in vals[i:i+8]) + ",")
        out.append(f"  {{ /* U+{cp:04X} */\n" + "\n".join(rows) + "\n  },")
    out.append("};")
    (ROOT / "assets/emoji16.h").write_text("\n".join(out) + "\n")
    print(f"wrote assets/emoji16.h ({len(CODEPOINTS)} emoji)")


if __name__ == "__main__":
    main()
