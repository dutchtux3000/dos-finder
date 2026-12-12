#!/usr/bin/env python3
"""Fail when a DXE exports the wrong set or imports an unknown name.

dxe3gen --show-exp must match the --export names exactly. --show-unres
must be a subset of the registered host symbols. Names in the C table
have no prefix. The DXE stores them with one leading underscore.

Every relative relocation must be a call or a jump. dxe3gen applies those
by overwriting the displacement. A parallel link that mixes another
object into the image can leave a relocation pointing at a symbol-table
string, and loading that file page-faults. The displacement left for an
unresolved symbol is -(site + 4).
"""

import argparse
import os
import re
import struct
import subprocess
import sys

ALLOW = (
    "fread",
    "fseek",
    "ftell",
    "memcmp",
    "free",
    "malloc",
    "memmove",
    "clearerr",
    "calloc",
    "strlen",
    "strcpy",
    "plat_block_alloc",
    "plat_block_free",
    "mp3_read_tags",
    "mp3_xing_samples",
    "__udivdi3",
    "__udivmoddi4",
)


def i32(data, off):
    return struct.unpack_from("<i", data, off)[0]


def u32(data, off):
    return struct.unpack_from("<I", data, off)[0]


def check_relocs(path):
    """Return an error string, or None when every relative reloc is a call."""
    data = open(path, "rb").read()
    if len(data) < 80 or u32(data, 0) != 0x31455844:
        return "is not a DXE3 file"
    symbol_offset = i32(data, 4)
    dep_size = i32(data, 48)
    n_unres = i32(data, 52)
    unres_size = i32(data, 60)
    sec_f_size = i32(data, 68)
    if (symbol_offset < 80 or dep_size < 0 or n_unres < 0 or unres_size < 0
            or sec_f_size < 0):
        return "has a header this check cannot read"
    discard = symbol_offset + sec_f_size
    scan = discard + dep_size
    end = scan + unres_size
    if discard > len(data) or end > len(data):
        return "is truncated"
    for _seen in range(n_unres):
        if scan + 4 > end:
            return "unresolved table is truncated"
        n_rel, n_abs = struct.unpack_from("<HH", data, scan)
        name_at = scan + 4
        try:
            stop = data.index(b"\0", name_at, end)
        except ValueError:
            return "unresolved table has a name that is not terminated"
        name = data[name_at:stop].decode("ascii", "replace")
        rel_at = stop + 1
        count = n_rel + n_abs
        if rel_at + count * 4 > end:
            return "unresolved reloc list for %s does not fit" % (name or "?")
        for slot in range(n_rel):
            off = i32(data, rel_at + slot * 4)
            if off < 1 or off + 4 > sec_f_size:
                return "relative reloc %s at %d is outside the code" % (name, off)
            prev = data[symbol_offset + off - 1]
            if prev not in (0xE8, 0xE9):
                return ("relative reloc %s at %d is not a call or jump (byte %#x)"
                        % (name, off, prev))
            add = i32(data, symbol_offset + off)
            expected = -(off + 4)
            if add != expected:
                return ("relative reloc %s at %d has displacement %d, expected %d"
                        % (name, off, add, expected))
        scan = rel_at + count * 4
    if scan != end:
        return "unresolved table size does not match the header"
    return None


def show(dxe3gen, dxe, flag):
    if os.path.dirname(dxe3gen):
        dxe3gen = os.path.abspath(dxe3gen)
    directory, filename = os.path.split(os.path.abspath(dxe))
    # dxe3gen's extension detection also sees dots in parent directories.
    out = subprocess.check_output([dxe3gen, flag, filename], cwd=directory, text=True)
    names = []
    for line in out.splitlines():
        line = line.strip()
        if line:
            names.append(line)
    return names


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dxe3gen", required=True)
    parser.add_argument("--dxe", required=True)
    parser.add_argument("--export", action="append", required=True)
    parser.add_argument("--host-exports")
    parser.add_argument("--dependency", help="DXE whose exports may satisfy imports")
    parser.add_argument("--app", action="store_true", help="reject app image hooks")
    args = parser.parse_args()
    if args.app:
        with open(args.dxe, "rb") as source:
            header = source.read(80)
        if len(header) != 80 or any(i32(header, off) != -1 for off in (72, 76)):
            parser.exit(1, f"dxe_unres: {args.dxe} declares an image hook or has a short header\n")
    if "DJDIR" not in os.environ or not os.environ["DJDIR"]:
        parser.exit(1, "dxe_unres: DJDIR is not set\n")
    exports = set(show(args.dxe3gen, args.dxe, "--show-exp"))
    wanted = set(args.export)
    if exports != wanted:
        extra = ", ".join(sorted(exports - wanted)) or "(none)"
        missing = ", ".join(sorted(wanted - exports)) or "(none)"
        parser.exit(1, "dxe_unres: %s exports drifted\n  extra: %s\n  missing: %s\n"
                    % (args.dxe, extra, missing))
    deps = show(args.dxe3gen, args.dxe, "--show-dep")
    wanted_deps = [os.path.basename(args.dependency)] if args.dependency else []
    if deps != wanted_deps:
        parser.exit(1, "dxe_unres: %s has unexpected dependencies: %s\n"
                    % (args.dxe, ", ".join(deps)))
    unres = set(show(args.dxe3gen, args.dxe, "--show-unres"))
    allow = {"_" + name for name in ALLOW}
    if args.host_exports:
        with open(args.host_exports, encoding="ascii") as source:
            names = source.read()
        allow = {"_" + name
                 for name in re.findall(r"^\s*DXE_EXPORT\((\w+)\)", names, re.M)}
        allow.update(re.findall(r"^NET_EXPORT\((\w+)\)", names, re.M))
    if args.dependency:
        allow.update(show(args.dxe3gen, args.dependency, "--show-exp"))
    bad = sorted(unres - allow)
    if bad:
        parser.exit(1, "dxe_unres: %s imports are not allowed: %s\n"
                    % (args.dxe, ", ".join(bad)))
    reloc = check_relocs(args.dxe)
    if reloc:
        parser.exit(1, "dxe_unres: %s %s\n" % (args.dxe, reloc))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit("dxe_unres: %s" % error)
