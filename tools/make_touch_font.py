"""Makes src/game/touch_font.h: the letters of Poppins SemiBold (SIL Open Font License) that the touch controls use.

python tools/make_touch_font.py Poppins-SemiBold.otf        (needs fontTools)
"""
import io
import string
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

font = TTFont(sys.argv[1])
options = subset.Options(layout_features=[], hinting=False, desubroutinize=True)
cut = subset.Subsetter(options)
cut.populate(text=string.ascii_letters + string.digits + " .,'-+?!:")
cut.subset(font)
out = io.BytesIO()
font.save(out)
data = out.getvalue()

lines = [",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
target = Path(__file__).parent.parent / "src/game/touch_font.h"
target.write_text(
    "// Poppins SemiBold, Copyright 2014-2017 Indian Type Foundry, SIL Open Font License 1.1 (scripts.sil.org/OFL).\n"
    "// Made by tools/make_touch_font.py.\n#pragma once\n\nconstexpr unsigned char kTouchFont[] = {\n"
    + "\n".join(lines) + "\n};\n", encoding="ascii", newline="\n")
print(len(data), "bytes")
