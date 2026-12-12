#!/usr/bin/env python3
"""Convert a BDF bitmap font to beeros's .bfnt (beer.font/load).

    scripts/bdf2font.py in.bdf out.bfnt [--latin1]

.bfnt, little-endian: a 32-byte header
    0  "BFNT"   4  u16 version (1)   6  u16 flags (1: per-glyph advances)
    8  u32 count  12 u16 width (cell)  14 u16 height (cell)  16 u16 stride
   18  u16 x-off (cell left of the pen)  20 u16 ascent  22 u16 advance
   24  u32 glyph-size  28 u16 line height (ascent + descent)
   30  u16 y-off (cell top above the line's top: glyphs taller than the
       font's ascent, like accented capitals, overhang the line)
then count u32 codepoints (ascending), count u8 advances (if flag 1,
padded to 4), count glyphs of glyph-size bytes: height rows of stride
bytes, leftmost pixel in bit 7, each glyph placed in the cell so that
the pen is at x-off and the baseline at ascent (from the cell's top).

--latin1 keeps codepoints below 256 only. Glyphs with ENCODING -1 are
dropped.
"""
import struct
import sys


def parse(path):
    props, glyphs = {}, []
    with open(path, encoding="latin-1") as f:
        lines = iter(f.read().splitlines())
    g = None
    for line in lines:
        parts = line.split()
        if not parts:
            continue
        k = parts[0]
        if g is None:
            if k == "STARTCHAR":
                g = {"name": " ".join(parts[1:])}
            elif k in ("FONT_ASCENT", "FONT_DESCENT", "PIXEL_SIZE"):
                props[k] = int(parts[1])
            elif k == "FONTBOUNDINGBOX":
                props[k] = [int(p) for p in parts[1:5]]
            continue
        if k == "ENCODING":
            g["cp"] = int(parts[1])
        elif k == "DWIDTH":
            g["adv"] = int(parts[1])
        elif k == "BBX":
            g["bbx"] = [int(p) for p in parts[1:5]]
        elif k == "BITMAP":
            w = g["bbx"][0]
            rows = []
            for _ in range(g["bbx"][1]):
                h = next(lines).strip()
                bits = int(h, 16) if h else 0
                rows.append((bits, len(h) * 4))
            g["rows"] = rows
        elif k == "ENDCHAR":
            glyphs.append(g)
            g = None
    return props, glyphs


def convert(src, dst, latin1=False):
    props, glyphs = parse(src)
    glyphs = [g for g in glyphs if g.get("cp", -1) >= 0 and (not latin1 or g["cp"] < 256)]
    glyphs.sort(key=lambda g: g["cp"])
    asc = props.get("FONT_ASCENT")
    desc = props.get("FONT_DESCENT")
    if asc is None or desc is None:
        bb = props["FONTBOUNDINGBOX"]
        asc, desc = bb[1] + bb[3], -bb[3]
    left = min(0, min(g["bbx"][2] for g in glyphs))
    right = max(max(g["bbx"][0] + g["bbx"][2] for g in glyphs), max(g["adv"] for g in glyphs))
    top = max(asc, max(g["bbx"][1] + g["bbx"][3] for g in glyphs))
    bottom = max(desc, max(-g["bbx"][3] for g in glyphs))
    xoff, width, height = -left, right - left, top + bottom
    stride = (width + 7) // 8
    size = stride * height
    advs = [g["adv"] for g in glyphs]
    mono = len(set(advs)) == 1
    adv = advs[0] if mono else max(set(advs), key=advs.count)

    bitmaps = bytearray()
    for g in glyphs:
        cell = [0] * height
        w, h, bx, by = g["bbx"]
        y0 = top - (by + h)               # first row of the glyph in the cell
        x0 = xoff + bx
        for r, (bits, nbits) in enumerate(g["rows"]):
            row = bits >> (nbits - w) if nbits >= w else bits << (w - nbits)
            cell[y0 + r] |= row << (stride * 8 - x0 - w)
        for row in cell:
            bitmaps += row.to_bytes(stride, "big")

    out = bytearray(b"BFNT")
    out += struct.pack("<HHIHHHHHHIHH", 1, 0 if mono else 1, len(glyphs),
                       width, height, stride, xoff, top, adv, size,
                       asc + desc, top - asc)
    out += b"".join(struct.pack("<I", g["cp"]) for g in glyphs)
    if not mono:
        out += bytes(advs)
        out += bytes(-len(advs) % 4)
    out += bitmaps
    with open(dst, "wb") as f:
        f.write(out)
    return {"glyphs": len(glyphs), "cell": (width, height), "x-off": xoff,
            "ascent": top, "line": asc + desc, "y-off": top - asc, "advance": adv, "mono": mono, "bytes": len(out)}


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 2:
        sys.exit(__doc__)
    print(args[1], convert(args[0], args[1], "--latin1" in sys.argv))
