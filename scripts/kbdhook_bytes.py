#!/usr/bin/env python3
"""Assemble src/platform/kbdhook.S into a C array for the DOS build."""

import argparse
import os
import re
import subprocess
import sys
import tempfile


def symbols(objdump, obj):
    text = subprocess.check_output([objdump, "-t", obj], text=True)
    found = {}
    for line in text.splitlines():
        match = re.search(
            r"([0-9a-fA-F]+)\s+(kbd_hook_begin|kbd_hook_entry|kbd_hook_end)\s*$",
            line,
        )
        if match:
            found[match.group(2)] = int(match.group(1), 16)
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--assembler", required=True)
    parser.add_argument("--objcopy", required=True)
    parser.add_argument("--objdump", required=True)
    parser.add_argument("--src", required=True)
    parser.add_argument("--out", required=True)
    args = parser.parse_args()

    tmp = tempfile.mkdtemp(prefix="kbdhook-")
    obj = os.path.join(tmp, "kbdhook.o")
    blob = os.path.join(tmp, "kbdhook.bin")
    subprocess.check_call([args.assembler, "-o", obj, args.src])
    sym = symbols(args.objdump, obj)
    for name in ("kbd_hook_begin", "kbd_hook_entry", "kbd_hook_end"):
        if name not in sym:
            sys.stderr.write("kbdhook_bytes: missing %s\n" % name)
            return 1
    begin = sym["kbd_hook_begin"]
    entry = sym["kbd_hook_entry"]
    end = sym["kbd_hook_end"]
    if begin != 0 or not (0 < entry < end):
        sys.stderr.write(
            "kbdhook_bytes: unexpected layout begin=%d entry=%d end=%d\n"
            % (begin, entry, end)
        )
        return 1
    subprocess.check_call(
        [args.objcopy, "-O", "binary", "-j", ".text", obj, blob]
    )
    data = open(blob, "rb").read()
    if len(data) < end:
        sys.stderr.write("kbdhook_bytes: binary shorter than the stub\n")
        return 1
    stub = data[:end]
    if stub[entry:entry + 4] != b"\x9c\x80\xfc\x4f":
        sys.stderr.write("kbdhook_bytes: expected pushf then cmp ah, 4Fh\n")
        return 1

    lines = [
        "/* Generated from src/platform/kbdhook.S. Do not edit. */",
        "static const unsigned char kbd_hook_stub[] = {",
    ]
    for i in range(0, len(stub), 12):
        chunk = stub[i:i + 12]
        parts = ", ".join("0x%02x" % b for b in chunk)
        lines.append("    %s," % parts)
    lines.append("};")
    lines.append("#define KBD_HOOK_ENTRY %d" % entry)
    lines.append("#define KBD_HOOK_OLDVEC 0")
    lines.append("")
    out = "\n".join(lines)
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    if os.path.exists(args.out):
        old = open(args.out, "r").read()
        if old == out:
            return 0
    open(args.out, "w").write(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
