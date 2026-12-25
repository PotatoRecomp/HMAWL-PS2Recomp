"""The pictures on the touch controls: src/game/touch_icons/*.svg, white shapes on a square of 1000.

python tools/make_touch_icons.py        makes src/game/touch_icons.h, a font of them, for the game

Edit an SVG or put another in its place (one path, only M, L, Q and Z), then run it. Needs fontTools.
"""
import io
import re
import sys
from pathlib import Path

HERE = Path(__file__).parent.parent / "src/game"
SVGS = HERE / "touch_icons"
SIZE = 1000


def make_header():
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen

    files = sorted(SVGS.glob("*.svg"))
    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    for file in files:
        pen = TTGlyphPen(None)
        data = re.search(r'\sd="([^"]*)"', file.read_text(encoding="utf-8")).group(1)
        for kind, numbers in re.findall(r"([A-Za-z])([^A-Za-z]*)", data):
            n = [round(float(v)) for v in re.findall(r"-?[\d.]+", numbers)]
            q = [(x, SIZE - y) for x, y in zip(n[::2], n[1::2])]
            if kind == "M":
                pen.moveTo(q[0])
            elif kind == "L":
                pen.lineTo(q[0])
            elif kind == "Q":
                pen.qCurveTo(*q)
            elif kind == "Z":
                pen.closePath()
            else:
                sys.exit(f"{file.name}: {kind} is not one of M, L, Q and Z")
        glyphs[file.stem] = pen.glyph()
    font = FontBuilder(SIZE, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap({0xE000 + i: file.stem for i, file in enumerate(files)})
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics({name: (SIZE, getattr(glyph, "xMin", 0)) for name, glyph in glyphs.items()})
    font.setupHorizontalHeader(ascent=SIZE, descent=0)
    font.setupPost(keepGlyphNames=False)
    out = io.BytesIO()
    font.save(out)
    data = out.getvalue()
    names = ", ".join("k" + "".join(w.capitalize() for w in f.stem.split("-")) + (" = 0xE000" if i == 0 else "") for i, f in enumerate(files))
    lines = [",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
    (HERE / "touch_icons.h").write_text(
        "// Made by tools/make_touch_icons.py from src/game/touch_icons/*.svg.\n#pragma once\n\n"
        f"namespace icon {{\nenum : unsigned short {{ {names}, kEnd }};\nconstexpr unsigned char kFont[] = {{\n"
        + "\n".join(lines) + "\n};\n} // namespace icon\n", encoding="ascii", newline="\n")
    print(len(files), "icons,", len(data), "bytes")


make_header()
