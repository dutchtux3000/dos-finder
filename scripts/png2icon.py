#!/usr/bin/env python3
"""Convert gfx/icons 32x32 PNGs to C arrays.

Host-only. Stdlib (struct + zlib). The Finder binary does not decode PNG.

Each opaque pixel must be an exact VGA/EGA color (the MGRX EGAR_* values).
Alpha below 128, or an indexed tRNS alpha below 128, is transparent.
Pixel values in the generated arrays:
  0     transparent
  1..16 EGA index + 1
        black, blue, green, cyan, red, magenta, brown, light gray,
        dark gray, light blue, light green, light cyan, light red,
        light magenta, yellow, white

The _16 array is the list-view icon. If gfx/icons/folder_16.png exists
(the 32x32 name plus _16), that 16x16 file is used. Otherwise the array
is a 2x2 reduction of the 32x32 image: a block that contains black and
transparency stays black so the outline survives; otherwise the majority
opaque color wins, and black wins a tie.
"""
from __future__ import print_function

import argparse
import os
import struct
import sys
import tempfile
import zlib

PNG_SIG = b"\x89PNG\r\n\x1a\n"

# MGRX mgrxcolr.h EGAR_* order.
EGA = (
    (0x00, 0x00, 0x00),  # 0 black
    (0x00, 0x00, 0xAA),  # 1 blue
    (0x00, 0xAA, 0x00),  # 2 green
    (0x00, 0xAA, 0xAA),  # 3 cyan
    (0xAA, 0x00, 0x00),  # 4 red
    (0xAA, 0x00, 0xAA),  # 5 magenta
    (0xAA, 0x55, 0x00),  # 6 brown
    (0xAA, 0xAA, 0xAA),  # 7 light gray
    (0x55, 0x55, 0x55),  # 8 dark gray
    (0x55, 0x55, 0xFF),  # 9 light blue
    (0x55, 0xFF, 0x55),  # 10 light green
    (0x55, 0xFF, 0xFF),  # 11 light cyan
    (0xFF, 0x55, 0x55),  # 12 light red
    (0xFF, 0x55, 0xFF),  # 13 light magenta
    (0xFF, 0xFF, 0x55),  # 14 yellow
    (0xFF, 0xFF, 0xFF),  # 15 white
)

EGA_NAMES = (
    "black",
    "blue",
    "green",
    "cyan",
    "red",
    "magenta",
    "brown",
    "light gray",
    "dark gray",
    "light blue",
    "light green",
    "light cyan",
    "light red",
    "light magenta",
    "yellow",
    "white",
)

# RGB complement of each EGA entry, snapped back onto the palette.
# brown <-> light blue is the nearest pair; the rest are exact.
INVERT = (15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)

EGA_INDEX = dict((rgb, i) for i, rgb in enumerate(EGA))

ICON_W = 32
ICON_H = 32
ICON_SMALL = 16


def paeth(a, b, c):
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def chunk_crc(tag, data):
    return zlib.crc32(tag + data) & 0xFFFFFFFF


def iter_chunks(data, label):
    if not data.startswith(PNG_SIG):
        raise ValueError("%s: not a PNG" % label)
    pos = 8
    while pos + 12 <= len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        if pos + 12 + length > len(data):
            raise ValueError("%s: truncated chunk" % label)
        tag = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + length]
        crc = struct.unpack(">I", data[pos + 8 + length : pos + 12 + length])[0]
        if crc != chunk_crc(tag, chunk):
            raise ValueError("%s: bad CRC on %s" % (label, tag.decode("ascii", "replace")))
        pos += 12 + length
        yield tag, chunk
        if tag == b"IEND":
            break


def unfilter(raw, height, stride, bpp, label):
    rows = []
    src = 0
    prev = bytearray(stride)
    for _y in range(height):
        if src + 1 + stride > len(raw):
            raise ValueError("%s: truncated IDAT" % label)
        ftype = raw[src]
        src += 1
        row = bytearray(raw[src : src + stride])
        src += stride
        for i in range(stride):
            left = row[i - bpp] if i >= bpp else 0
            up = prev[i]
            upleft = prev[i - bpp] if i >= bpp else 0
            x = row[i]
            if ftype == 0:
                val = x
            elif ftype == 1:
                val = (x + left) & 255
            elif ftype == 2:
                val = (x + up) & 255
            elif ftype == 3:
                val = (x + ((left + up) // 2)) & 255
            elif ftype == 4:
                val = (x + paeth(left, up, upleft)) & 255
            else:
                raise ValueError("%s: bad filter %d" % (label, ftype))
            row[i] = val
        rows.append(row)
        prev = row
    return rows


def unpack_bits(row, width, bit_depth):
    out = []
    if bit_depth == 8:
        if len(row) < width:
            raise ValueError("short row")
        return list(row[:width])
    if bit_depth not in (1, 2, 4):
        raise ValueError("bit depth %d" % bit_depth)
    for i in range(width):
        bits_per = bit_depth
        group = 8 // bits_per
        b = row[i // group]
        shift = (group - 1 - (i % group)) * bits_per
        mask = (1 << bits_per) - 1
        out.append((b >> shift) & mask)
    return out


def sample_bytes(row, x, n, bit_depth):
    if bit_depth == 8:
        i = x * n
        return list(row[i : i + n])
    if bit_depth == 16:
        i = x * n * 2
        return [row[i + k * 2] for k in range(n)]
    raise ValueError("bit depth %d" % bit_depth)


def decode_png_rgba(data, label):
    width = height = None
    bit_depth = color_type = interlace = None
    palette = None
    trns = None
    idat = []
    for tag, chunk in iter_chunks(data, label):
        if tag == b"IHDR":
            width, height, bit_depth, color_type, comp, filt, interlace = (
                struct.unpack(">IIBBBBB", chunk)
            )
            if comp != 0 or filt != 0:
                raise ValueError("%s: unsupported PNG compression/filter" % label)
        elif tag == b"PLTE":
            if len(chunk) % 3 != 0:
                raise ValueError("%s: bad PLTE" % label)
            palette = [
                (chunk[i], chunk[i + 1], chunk[i + 2])
                for i in range(0, len(chunk), 3)
            ]
        elif tag == b"tRNS":
            trns = chunk
        elif tag == b"IDAT":
            idat.append(chunk)
        elif tag == b"IEND":
            break
    if width is None:
        raise ValueError("%s: missing IHDR" % label)
    if interlace:
        raise ValueError("%s: interlaced PNG not supported" % label)
    if color_type not in (0, 2, 3, 4, 6):
        raise ValueError("%s: color type %d not supported" % (label, color_type))
    if color_type == 3 and palette is None:
        raise ValueError("%s: indexed PNG missing PLTE" % label)
    if bit_depth == 16 and color_type not in (0, 2, 4, 6):
        raise ValueError("%s: bit depth 16 is not supported" % label)
    if bit_depth not in (1, 2, 4, 8, 16):
        raise ValueError("%s: bit depth %d not supported" % (label, bit_depth))
    if color_type in (2, 6) and bit_depth not in (8, 16):
        raise ValueError("%s: RGB bit depth %d not supported" % (label, bit_depth))
    if color_type in (0, 4) and bit_depth not in (1, 2, 4, 8, 16):
        raise ValueError("%s: gray bit depth %d not supported" % (label, bit_depth))
    if color_type == 3 and bit_depth not in (1, 2, 4, 8):
        raise ValueError("%s: indexed bit depth %d not supported" % (label, bit_depth))

    if color_type == 0:
        channels = 1
    elif color_type == 2:
        channels = 3
    elif color_type == 3:
        channels = 1
    elif color_type == 4:
        channels = 2
    else:
        channels = 4

    if bit_depth >= 8:
        bpp = channels * (2 if bit_depth == 16 else 1)
        stride = width * bpp
    else:
        bpp = 1
        stride = (width * channels * bit_depth + 7) // 8

    raw = zlib.decompress(b"".join(idat))
    rows = unfilter(raw, height, stride, bpp, label)

    trns_rgb = None
    trns_gray = None
    trns_index = None
    if trns:
        if color_type == 3:
            trns_index = list(trns)
        elif color_type == 0:
            if len(trns) < 2:
                raise ValueError("%s: bad tRNS" % label)
            trns_gray = struct.unpack(">H", trns[:2])[0]
        elif color_type == 2:
            if len(trns) < 6:
                raise ValueError("%s: bad tRNS" % label)
            trns_rgb = struct.unpack(">HHH", trns[:6])

    pixels = []
    for y in range(height):
        out = []
        if color_type == 3 and bit_depth < 8:
            idxs = unpack_bits(rows[y], width, bit_depth)
        elif color_type == 0 and bit_depth < 8:
            idxs = unpack_bits(rows[y], width, bit_depth)
        else:
            idxs = None
        for x in range(width):
            if color_type == 3:
                idx = idxs[x] if idxs is not None else rows[y][x]
                if idx >= len(palette):
                    raise ValueError("%s: palette index %d at %d,%d" % (label, idx, x, y))
                r, g, b = palette[idx]
                if trns_index is not None and idx < len(trns_index):
                    a = trns_index[idx]
                else:
                    a = 255
            elif color_type == 0:
                if bit_depth < 8:
                    gsv = idxs[x]
                    # Scale 1/2/4-bit gray up to 8-bit the PNG way.
                    gsv = (gsv * 255) // ((1 << bit_depth) - 1)
                    a = 255
                else:
                    gsv = sample_bytes(rows[y], x, 1, bit_depth)[0]
                    a = 255
                    if trns_gray is not None and gsv == (trns_gray & 0xFF):
                        a = 0
                r = g = b = gsv
            elif color_type == 4:
                gsv, a = sample_bytes(rows[y], x, 2, bit_depth)
                r = g = b = gsv
            elif color_type == 2:
                r, g, b = sample_bytes(rows[y], x, 3, bit_depth)
                a = 255
                if trns_rgb is not None and (r, g, b) == (
                    trns_rgb[0] & 0xFF,
                    trns_rgb[1] & 0xFF,
                    trns_rgb[2] & 0xFF,
                ):
                    a = 0
            else:
                r, g, b, a = sample_bytes(rows[y], x, 4, bit_depth)
            out.append((r, g, b, a))
        pixels.append(out)
    return width, height, pixels


def decode_png(data, label):
    """Decode to palette indices: 0 transparent, 1..16 = EGA index + 1."""
    width, height, rgba = decode_png_rgba(data, label)
    pixels = []
    for y, row in enumerate(rgba):
        out = []
        for x, (r, g, b, a) in enumerate(row):
            out.append(match_ega(r, g, b, a, label, x, y))
        pixels.append(out)
    return width, height, pixels


def nearest_ega(rgb):
    best_i = 0
    best_d = None
    for i, (er, eg, eb) in enumerate(EGA):
        d = (rgb[0] - er) ** 2 + (rgb[1] - eg) ** 2 + (rgb[2] - eb) ** 2
        if best_d is None or d < best_d:
            best_d = d
            best_i = i
    return best_i


def match_ega(r, g, b, a, label, x, y):
    if a < 128:
        return 0
    rgb = (r, g, b)
    if rgb not in EGA_INDEX:
        near = nearest_ega(rgb)
        er, eg, eb = EGA[near]
        raise ValueError(
            "%s: pixel %d,%d is #%02X%02X%02X, not an EGA color (nearest %s #%02X%02X%02X)"
            % (label, x, y, r, g, b, EGA_NAMES[near], er, eg, eb)
        )
    return EGA_INDEX[rgb] + 1


def reduce_block(block):
    opaque = [v for v in block if v]
    if not opaque:
        return 0
    # Outline pixel against the desktop: keep it.
    if 1 in block and 0 in block:
        return 1
    counts = {}
    for v in opaque:
        counts[v] = counts.get(v, 0) + 1
    best = max(counts.values())
    winners = [v for v in counts if counts[v] == best]
    if 1 in winners:
        return 1
    return winners[0]


def reduce_32(pixels):
    out = []
    for by in range(16):
        row = []
        for bx in range(16):
            block = (
                pixels[by * 2][bx * 2],
                pixels[by * 2][bx * 2 + 1],
                pixels[by * 2 + 1][bx * 2],
                pixels[by * 2 + 1][bx * 2 + 1],
            )
            row.append(reduce_block(block))
        out.append(row)
    return out


def load_list(path):
    items = []
    with open(path, "r") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split()
            if len(parts) != 2:
                raise ValueError("icons list: expected 'file ident': %s" % line)
            ident = parts[1]
            if not ident.replace("_", "").isalnum() or ident[0].isdigit():
                raise ValueError("icons list: bad ident %s" % ident)
            items.append((parts[0], ident))
    if not items:
        raise ValueError("icons list: no icons")
    return items


def emit_array(lines, name, rows):
    lines.append("static const unsigned char %s[] = {" % name)
    for row in rows:
        lines.append("    " + ",".join(str(v) for v in row) + ",")
    lines.append("};")
    lines.append("")


def emit_header(out_path, icons):
    lines = [
        "/* Generated by scripts/png2icon.py — do not edit. */",
        "#ifndef FINDER_ICONS_DATA_H",
        "#define FINDER_ICONS_DATA_H",
        "",
        "#define FINDER_ICON_W 32",
        "#define FINDER_ICON_H 32",
        "#define FINDER_ICON_SMALL 16",
        "/* 0 = transparent, 1..16 = EGA index + 1. */",
        "",
    ]
    for ident, _filename, pixels, small in icons:
        emit_array(lines, "finder_icon_%s" % ident, pixels)
        emit_array(lines, "finder_icon_%s_16" % ident, small)
    lines.append("#endif")
    lines.append("")
    text = "\n".join(lines)
    tmp = out_path + ".tmp"
    os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)
    with open(tmp, "w") as f:
        f.write(text)
    os.replace(tmp, out_path)


def small_filename(filename):
    """folder.png -> folder_16.png. Same directory, same extension."""
    stem, ext = os.path.splitext(filename)
    if ext == "":
        ext = ".png"
    return stem + "_16" + ext


def require_opaque(filename, pixels):
    opaque = sum(1 for row in pixels for v in row if v)
    if opaque == 0:
        raise ValueError("%s: no opaque pixels" % filename)


def load_icon_file(path, filename, expect_w, expect_h):
    with open(path, "rb") as f:
        data = f.read()
    w, h, pixels = decode_png(data, filename)
    if w != expect_w or h != expect_h:
        raise ValueError(
            "%s: expected %dx%d, got %dx%d" % (filename, expect_w, expect_h, w, h)
        )
    require_opaque(filename, pixels)
    return pixels


def load_small(directory, filename, pixels32):
    name = small_filename(filename)
    path = os.path.join(directory, name)
    if not os.path.isfile(path):
        return reduce_32(pixels32)
    return load_icon_file(path, name, ICON_SMALL, ICON_SMALL)


def load_icons(directory, items):
    icons = []
    for filename, ident in items:
        path = os.path.join(directory, filename)
        pixels = load_icon_file(path, filename, ICON_W, ICON_H)
        icons.append((ident, filename, pixels, load_small(directory, filename, pixels)))
    return icons


def png_chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", chunk_crc(tag, data))


def write_png(path, width, height, rgba_rows):
    """RGBA8 PNG. rgba_rows[y][x] = (r, g, b, a)."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw.extend(rgba_rows[y][x])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = PNG_SIG + png_chunk(b"IHDR", ihdr) + png_chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += png_chunk(b"IEND", b"")
    tmp = path + ".tmp"
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(tmp, "wb") as f:
        f.write(png)
    os.replace(tmp, path)


def pix_rgba(v):
    if v == 0:
        return (0, 0, 0, 0)
    r, g, b = EGA[v - 1]
    return (r, g, b, 255)


def invert_pix(v):
    if v == 0:
        return 0
    return INVERT[v - 1] + 1


def scale_nearest(pixels, factor):
    h = len(pixels)
    w = len(pixels[0])
    out = []
    for y in range(h * factor):
        row = []
        sy = y // factor
        for x in range(w * factor):
            row.append(pixels[sy][x // factor])
        out.append(row)
    return out


def write_preview(path, icons):
    """Contact sheet: normal, 16x16 blown back up, inverted, inverted on black."""
    scale = 6
    cell = ICON_W * scale
    gap = 8
    cols = len(icons)
    width = cols * cell + (cols + 1) * gap
    row_h = cell
    height = 4 * row_h + 5 * gap
    # White / dark-gray checker. Every EGA color stays visible on one of the two.
    white = 16
    dark = 9
    sheet = [[white for _ in range(width)] for _ in range(height)]

    def checker(x, y):
        sx = x // scale
        sy = y // scale
        if (sx + sy) % 2 == 0:
            return white
        return dark

    def paint_icon(px, col, row, backdrop):
        ox = gap + col * (cell + gap)
        oy = gap + row * (row_h + gap)
        big = scale_nearest(px, scale)
        for y in range(cell):
            for x in range(cell):
                v = big[y][x]
                if v == 0:
                    if backdrop is None:
                        sheet[oy + y][ox + x] = checker(x, y)
                    else:
                        sheet[oy + y][ox + x] = backdrop
                else:
                    sheet[oy + y][ox + x] = v

    for i, (_ident, _filename, pixels, small) in enumerate(icons):
        paint_icon(pixels, i, 0, None)
        up = scale_nearest(small, 2)
        paint_icon(up, i, 1, None)
        inv = [[invert_pix(v) for v in row] for row in pixels]
        paint_icon(inv, i, 2, None)
        paint_icon(inv, i, 3, 1)

    rgba = [[pix_rgba(v) for v in row] for row in sheet]
    write_png(path, width, height, rgba)


def self_test():
    def indexed(w, h, palette, indices, trns, bit_depth=8):
        raw = bytearray()
        for y in range(h):
            raw.append(0)
            if bit_depth == 8:
                for x in range(w):
                    raw.append(indices[y][x])
            elif bit_depth == 4:
                x = 0
                while x < w:
                    hi = indices[y][x] & 0x0F
                    lo = indices[y][x + 1] & 0x0F if x + 1 < w else 0
                    raw.append((hi << 4) | lo)
                    x += 2
            else:
                raise ValueError("test bit depth")
        ihdr = struct.pack(">IIBBBBB", w, h, bit_depth, 3, 0, 0, 0)
        plte = bytearray()
        for rgb in palette:
            plte.extend(rgb)
        png = PNG_SIG + png_chunk(b"IHDR", ihdr) + png_chunk(b"PLTE", bytes(plte))
        if trns is not None:
            png += png_chunk(b"tRNS", bytes(trns))
        png += png_chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + png_chunk(b"IEND", b"")
        return png

    pal = [(0, 0, 0), (0xFF, 0xFF, 0xFF)]
    idx = [[0, 1], [1, 0]]
    w, h, px = decode_png(indexed(2, 2, pal, idx, [0]), "t-indexed")
    assert (w, h) == (2, 2), (w, h)
    assert px == [[0, 16], [16, 0]], px

    bad_pal = [(0, 0, 0), (0xFF, 0x00, 0x00)]
    try:
        decode_png(indexed(1, 1, bad_pal, [[1]], None), "t-bad")
    except ValueError as e:
        if "not an EGA color" not in str(e):
            raise
    else:
        raise AssertionError("self-test: bad color was accepted")

    # RGBA with a transparent pixel and exact blue.
    raw = bytearray()
    raw.append(0)
    raw.extend((0, 0, 0, 0, 0x00, 0x00, 0xAA, 255))
    ihdr = struct.pack(">IIBBBBB", 2, 1, 8, 6, 0, 0, 0)
    png = PNG_SIG + png_chunk(b"IHDR", ihdr)
    png += png_chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + png_chunk(b"IEND", b"")
    _w, _h, px = decode_png(png, "t-rgba")
    assert px == [[0, 2]], px

    # 4-bit indexed: high nibble transparent, low nibble white.
    pal = [(0, 0, 0), (0xFF, 0xFF, 0xFF)]
    _w, _h, px = decode_png(indexed(2, 1, pal, [[0, 1]], [0], bit_depth=4), "t-4bit")
    assert px == [[0, 16]], px

    assert reduce_block((0, 0, 0, 0)) == 0
    assert reduce_block((1, 0, 14, 14)) == 1
    assert reduce_block((14, 14, 14, 1)) == 14
    assert reduce_block((1, 14, 14, 14)) == 14
    assert INVERT[INVERT[6]] == 6
    assert INVERT[0] == 15 and INVERT[15] == 0
    assert small_filename("folder.png") == "folder_16.png"
    assert small_filename("program.png") == "program_16.png"

    def solid(n, value):
        rgb = pix_rgba(value)
        return [[rgb for _x in range(n)] for _y in range(n)]

    tmp = tempfile.mkdtemp(prefix="png2icon-")
    try:
        write_png(os.path.join(tmp, "folder.png"), 32, 32, solid(32, 16))
        icons = load_icons(tmp, [("folder.png", "folder")])
        assert icons[0][3][0][0] == 16, icons[0][3][0][0]
        write_png(os.path.join(tmp, "folder_16.png"), 16, 16, solid(16, 2))
        icons = load_icons(tmp, [("folder.png", "folder")])
        assert icons[0][3][0][0] == 2, icons[0][3][0][0]
        assert all(v == 2 for row in icons[0][3] for v in row)
        write_png(os.path.join(tmp, "folder_16.png"), 32, 32, solid(32, 2))
        try:
            load_icons(tmp, [("folder.png", "folder")])
        except ValueError as e:
            if "expected 16x16" not in str(e):
                raise
        else:
            raise AssertionError("self-test: wrong-size _16 icon was accepted")
    finally:
        for name in os.listdir(tmp):
            os.remove(os.path.join(tmp, name))
        os.rmdir(tmp)
    return 0


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--out")
    ap.add_argument("--dir")
    ap.add_argument("--list")
    ap.add_argument("--preview", help="write a contact sheet PNG")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)

    if args.self_test:
        return self_test()
    if not args.out or not args.dir or not args.list:
        ap.error("--out, --dir, and --list are required")

    icons = load_icons(args.dir, load_list(args.list))
    emit_header(args.out, icons)
    if args.preview:
        write_preview(args.preview, icons)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except Exception as e:
        print("png2icon: %s" % e, file=sys.stderr)
        sys.exit(1)
