#!/usr/bin/env python3
"""Snap icon PNGs to the nearest VGA/EGA color.

Rewrites a file only when a pixel changes. Transparent pixels (alpha
below 128) stay transparent. The icon build runs this before converting
so a PNG from an editor does not have to use the exact palette.

    python3 scripts/fix-icon-ega.py
    python3 scripts/fix-icon-ega.py gfx/icons/folder.png
"""
from __future__ import print_function

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import png2icon


def repo_root():
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def canonical(r, g, b, a):
    """Return (rgba, changed). Transparent stays transparent."""
    if a < 128:
        return (0, 0, 0, 0), False
    rgb = (r, g, b)
    if rgb in png2icon.EGA_INDEX and a == 255:
        return (r, g, b, 255), False
    if rgb in png2icon.EGA_INDEX:
        return (r, g, b, 255), True
    idx = png2icon.nearest_ega(rgb)
    er, eg, eb = png2icon.EGA[idx]
    return (er, eg, eb, 255), True


def write_indexed(path, width, height, index_rows):
    """16 EGA colors. Index 0 is transparent."""
    raw = bytearray()
    for row in index_rows:
        raw.append(0)
        raw.extend(row)
    ihdr = png2icon.struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)
    plte = bytearray([0, 0, 0])
    for rgb in png2icon.EGA:
        plte.extend(rgb)
    png = png2icon.PNG_SIG
    png += png2icon.png_chunk(b"IHDR", ihdr)
    png += png2icon.png_chunk(b"PLTE", bytes(plte))
    png += png2icon.png_chunk(b"tRNS", bytes([0]))
    png += png2icon.png_chunk(b"IDAT", png2icon.zlib.compress(bytes(raw), 9))
    png += png2icon.png_chunk(b"IEND", b"")
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(png)
    os.replace(tmp, path)


def snap_file(path):
    name = os.path.basename(path)
    with open(path, "rb") as f:
        data = f.read()
    width, height, rgba = png2icon.decode_png_rgba(data, name)
    index_rows = []
    changes = {}
    nchanged = 0
    for row in rgba:
        irow = []
        for r, g, b, a in row:
            (nr, ng, nb, na), changed = canonical(r, g, b, a)
            if na == 0:
                irow.append(0)
            else:
                irow.append(png2icon.EGA_INDEX[(nr, ng, nb)] + 1)
            if changed:
                nchanged += 1
                key = ((r, g, b), (nr, ng, nb))
                changes[key] = changes.get(key, 0) + 1
        index_rows.append(irow)
    if nchanged == 0:
        print("%s: already EGA colors" % name)
        return 0
    write_indexed(path, width, height, index_rows)
    print("%s: snapped %d pixel%s" % (name, nchanged, "" if nchanged == 1 else "s"))
    for (src, dst), count in sorted(changes.items(), key=lambda item: -item[1]):
        si = png2icon.nearest_ega(dst)
        print(
            "  %d x #%02X%02X%02X -> %s #%02X%02X%02X"
            % (count, src[0], src[1], src[2], png2icon.EGA_NAMES[si], dst[0], dst[1], dst[2])
        )
    return nchanged


def icon_paths(directory, list_path):
    paths = []
    for filename, _ident in png2icon.load_list(list_path):
        path = os.path.join(directory, filename)
        if not os.path.isfile(path):
            raise ValueError("missing %s" % path)
        paths.append(path)
        small = os.path.join(directory, png2icon.small_filename(filename))
        if os.path.isfile(small):
            paths.append(small)
    return paths


def main(argv):
    root = repo_root()
    ap = argparse.ArgumentParser(description="Snap icon PNGs to the nearest EGA color.")
    ap.add_argument("files", nargs="*", help="PNG files to fix. Default: gfx/icons from icons.txt")
    ap.add_argument("--dir", default=os.path.join(root, "gfx", "icons"))
    ap.add_argument("--list", default=os.path.join(root, "gfx", "icons", "icons.txt"))
    args = ap.parse_args(argv)
    if args.files:
        paths = args.files
    else:
        paths = icon_paths(args.dir, args.list)
    total = 0
    for path in paths:
        total += snap_file(path)
    if total:
        print("fix-icon-ega: %d pixel%s changed" % (total, "" if total == 1 else "s"))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except Exception as e:
        print("fix-icon-ega: %s" % e, file=sys.stderr)
        sys.exit(1)
