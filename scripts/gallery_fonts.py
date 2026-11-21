#!/usr/bin/env python3
"""Embed MGRX pc/px fonts that libmgrx does not already link.

Without --symbol, write a header the UI gallery includes. With --symbol,
write one compilation unit that defines that GrFont for Finder. The faces
are public domain (see third_party/mgrx-1.5.1/fonts/_fonts.dir).
"""

import argparse
import struct
import sys

HEADER = struct.Struct("<IIHHHHHHHH")
NAME_AT = 24
FAMILY_AT = 40
HEADER_BYTES = 56

ENCODINGS = {
    0: "GR_FONTENC_UNKNOWN",
    1: "GR_FONTENC_CP437",
    2: "GR_FONTENC_CP850",
    3: "GR_FONTENC_CP1252",
    4: "GR_FONTENC_ISO_8859_1",
    5: "GR_FONTENC_UNICODE",
    6: "GR_FONTENC_MGRX512",
    7: "GR_FONTENC_ISO_8859_5",
    8: "GR_FONTENC_ISO_8859_7",
    9: "GR_FONTENC_CP437EXT",
    10: "GR_FONTENC_CP1251",
    11: "GR_FONTENC_CP1253",
}


def c_symbol(path):
    stem = path.rsplit("/", 1)[-1]
    if stem.endswith(".fnt"):
        stem = stem[:-4]
    stem = stem.replace("-", "_")
    if stem.startswith("pc"):
        return "g_embed_pc" + stem[2:]
    if stem.startswith("px"):
        return "g_embed_px" + stem[2:]
    raise SystemExit("not a pc or px font: %s" % path)


def c_string(text):
    out = []
    for ch in text:
        o = ord(ch)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif o < 32 or o > 126:
            out.append("\\%03o" % o)
        else:
            out.append(ch)
    return "".join(out)


def field(data, at):
    raw = data[at:at + 16]
    end = raw.find(b"\0")
    if end >= 0:
        raw = raw[:end]
    return raw.decode("ascii")


def load_font(path):
    data = open(path, "rb").read()
    if len(data) < HEADER_BYTES:
        raise SystemExit("%s: short header" % path)
    (magic, bmpsize, width, height, minc, maxc, isfixed, enc, base,
     und) = HEADER.unpack_from(data, 0)
    if magic != 0x19590214:
        raise SystemExit("%s: not an MGRX font (magic %08x)" % (path, magic))
    if isfixed == 0:
        raise SystemExit("%s: proportional fonts are not embedded here" % path)
    count = maxc - minc + 1
    if count < 1:
        raise SystemExit("%s: empty font" % path)
    row = (width + 7) // 8
    expect = row * height * count
    if bmpsize != expect:
        raise SystemExit("%s: bitmap %u, expected %u" % (path, bmpsize, expect))
    if len(data) < HEADER_BYTES + bmpsize:
        raise SystemExit("%s: truncated bitmap" % path)
    name = field(data, NAME_AT)
    if name.endswith(".fnt"):
        name = name[:-4]
    family = field(data, FAMILY_AT)
    if family == "":
        family = "pc"
    if enc not in ENCODINGS:
        raise SystemExit("%s: unknown encoding %u" % (path, enc))
    ulpos = height - und if und < height else 0
    return {
        "symbol": c_symbol(path),
        "name": name,
        "family": family,
        "width": width,
        "height": height,
        "minc": minc,
        "count": count,
        "encoding": ENCODINGS[enc],
        "baseline": base,
        "ulpos": ulpos,
        "ulheight": und if und > 0 else 1,
        "bitmap": data[HEADER_BYTES:HEADER_BYTES + bmpsize],
        "glyph": row * height,
    }


def emit_bytes(out, bitmap):
    line = "    "
    for i, byte in enumerate(bitmap):
        piece = "0x%02x," % byte
        if len(line) + len(piece) > 78:
            out.write(line.rstrip() + "\n")
            line = "    "
        line += piece
        if (i + 1) % 4096 == 0:
            out.write(line.rstrip() + "\n")
            line = "    "
    if line.strip():
        out.write(line.rstrip() + "\n")


def c_ident(symbol):
    if symbol == "" or not (
            symbol[0].isalpha() or symbol[0] == "_"):
        raise SystemExit("not a C identifier: %s" % symbol)
    for ch in symbol:
        if not (ch.isalnum() or ch == "_"):
            raise SystemExit("not a C identifier: %s" % symbol)


def emit_font(out, font, symbol, export):
    c_ident(symbol)
    count = font["count"]
    width = font["width"]
    glyph = font["glyph"]
    face = "" if export else "static "
    out.write("static unsigned char %s_bits[] = {\n" % symbol)
    emit_bytes(out, font["bitmap"])
    out.write("};\n\n")
    out.write("%sstruct {\n" % face)
    out.write("    GrFont font;\n")
    out.write("    GrFontChrInfo rest[%d];\n" % (count - 1))
    out.write("} %s = {\n" % symbol)
    out.write("    {\n")
    out.write("        {\n")
    out.write('            "%s", "%s",\n' % (
        c_string(font["name"]), c_string(font["family"])))
    out.write("            0, 0, 1, GR_FONTCVT_NONE,\n")
    out.write("            %u, %u, %u, %u, %u,\n" % (
        width, font["height"], font["baseline"], font["ulpos"],
        font["ulheight"]))
    out.write("            %u, %u, %s,\n" % (
        font["minc"], count, font["encoding"]))
    out.write("            0, 0, 0, 0, 0\n")
    out.write("        },\n")
    out.write("        (char *)%s_bits,\n" % symbol)
    out.write("        0,\n")
    out.write("        %u, %u,\n" % (width, width))
    out.write("        0, 0,\n")
    out.write("        { 0, 0, 0, 0, 0, 0, 0 },\n")
    out.write("        { { %u, 0 } }\n" % width)
    out.write("    },\n")
    out.write("    {\n")
    line = "        "
    for i in range(1, count):
        piece = "{ %u, %u }," % (width, i * glyph)
        if len(line) + len(piece) > 78:
            out.write(line.rstrip() + "\n")
            line = "        "
        line += piece
    if line.strip():
        out.write(line.rstrip() + "\n")
    out.write("    }\n")
    out.write("};\n\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True)
    parser.add_argument("--symbol", default="",
                        help="emit one .c unit that defines this GrFont")
    parser.add_argument("fonts", nargs="+")
    args = parser.parse_args()
    loaded = [load_font(path) for path in args.fonts]
    if args.symbol:
        if len(loaded) != 1:
            raise SystemExit("--symbol embeds exactly one font")
        c_ident(args.symbol)
    with open(args.out, "w", encoding="ascii") as out:
        out.write("/* Generated by scripts/gallery_fonts.py. Do not edit.\n")
        if args.symbol:
            out.write(" * Public-domain face linked into Finder. The glyph\n")
            out.write(" * table continues past chrinfo[0].\n")
            out.write(" */\n")
            out.write("#include <mgrx.h>\n\n")
            emit_font(out, loaded[0], args.symbol, True)
        else:
            out.write(" * Public-domain PC and PX faces that libmgrx does not\n")
            out.write(" * link. Include this only from the UI gallery, after mgrx.h.\n")
            out.write(" */\n")
            out.write("#ifndef GALLERY_FONTS_H\n")
            out.write("#define GALLERY_FONTS_H\n\n")
            for font in loaded:
                emit_font(out, font, font["symbol"], False)
            out.write("#endif\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
