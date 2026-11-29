#!/usr/bin/env python3
"""Regenerate src/demo_pages.h from corpus/index.html and corpus/article.html."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

def emit(name, data):
    out = [f"static const unsigned char {name}[] = {{"]
    for i in range(0, len(data), 16):
        row = ",".join(f"0x{b:02x}" for b in data[i:i+16])
        out.append(f"    {row},")
    out.append("};")
    out.append(f"static const int {name}_len = {len(data)};\n")
    return "\n".join(out)

def main():
    index = (ROOT / "corpus/index.html").read_bytes()
    article = (ROOT / "corpus/article.html").read_bytes()
    text = "/* Generated from corpus/. */\n#pragma once\n\n"
    text += emit("s2m_demo_index", index) + "\n"
    text += emit("s2m_demo_article", article)
    (ROOT / "src/demo_pages.h").write_text(text)
    print(f"demo_pages.h: index={len(index)} article={len(article)}")

if __name__ == "__main__":
    main()
