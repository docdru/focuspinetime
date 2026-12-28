#!/usr/bin/env python3
"""Builds the small icon font of the watch from protocol/icons.json.

Usage: build_font.py <materialdesignicons-webfont.ttf> <materialdesignicons.css>
The two inputs come from the npm package @mdi/font (Apache-2.0). Needs fonttools.
"""
import json
import re
import sys
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.svgLib.path import parse_path
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "firmware/src/displayapp/fonts/kids-icons/kids-icons.ttf"
EM = 1200  # 24 units of the icon grid x 50


def main() -> None:
    src = TTFont(sys.argv[1])
    css = Path(sys.argv[2]).read_text()
    codes = {n: int(c, 16) for n, c in re.findall(r'\.mdi-([a-z0-9-]+)::before\s*\{\s*content:\s*"\\([0-9A-F]+)"', css)}
    cmap, glyph_set = src.getBestCmap(), src.getGlyphSet()
    scale = EM / src["head"].unitsPerEm
    descent = src["hhea"].descent
    custom = json.loads((Path(__file__).parent / "custom.json").read_text())

    glyphs, mapping = {".notdef": TTGlyphPen(None).glyph()}, {}
    for icon in json.loads((ROOT / "protocol/icons.json").read_text())["icons"]:
        pen = TTGlyphPen(None)
        name = icon["glyph"]
        if name.startswith("custom:"):
            # SVG: y points down, 24 x 24 grid. Flipping it keeps the winding consistent for TrueType.
            flipped = TransformPen(Cu2QuPen(pen, 1.0, reverse_direction=False), (EM / 24, 0, 0, -EM / 24, 0, EM))
            parse_path(custom[name[7:]], flipped)
        else:
            glyph_set[cmap[codes[name]]].draw(TransformPen(pen, (scale, 0, 0, scale, 0, -descent * scale)))
        glyph_name = f"icon{icon['id']}"
        glyphs[glyph_name] = pen.glyph()
        mapping[0xE000 + icon["id"]] = glyph_name

    fb = FontBuilder(EM, isTTF=True)
    fb.setupGlyphOrder(list(glyphs))
    fb.setupCharacterMap(mapping)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (EM, getattr(g, "xMin", 0) or 0) for n, g in glyphs.items()})
    fb.setupHorizontalHeader(ascent=EM, descent=0)
    fb.setupNameTable({"familyName": "FocusPineTime Icons", "styleName": "Regular"})
    fb.setupOS2(sTypoAscender=EM, sTypoDescender=0, usWinAscent=EM, usWinDescent=0)
    fb.setupPost()
    OUT.parent.mkdir(exist_ok=True)
    fb.save(OUT)
    print(f"{OUT}: {len(mapping)} icons, {OUT.stat().st_size} bytes")


main()
