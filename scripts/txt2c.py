#!/usr/bin/env python3
"""Turn a text file into a C string header that the executable can link."""

import argparse
import os


def c_escape(text):
    out = []
    for ch in text:
        o = ord(ch)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\t":
            out.append("\\t")
        elif o < 32 or o > 126:
            out.append("\\%03o" % o)
        else:
            out.append(ch)
    return "".join(out)


def emit_line(out, line):
    """One source line, as adjacent string literals ending in \\n."""
    if line == "":
        out.write('    "\\n"\n')
        return
    while line:
        chunk = line[:60]
        line = line[60:]
        if line:
            out.write('    "%s"\n' % c_escape(chunk))
        else:
            out.write('    "%s\\n"\n' % c_escape(chunk))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--src", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--name", required=True)
    args = parser.parse_args()

    raw = open(args.src, "rb").read()
    raw = raw.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    text = raw.decode("latin-1")
    if text and not text.endswith("\n"):
        text += "\n"
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]

    parent = os.path.dirname(args.out)
    if parent:
        os.makedirs(parent, exist_ok=True)
    handle = open(args.out, "w")
    try:
        handle.write("/* Generated from %s. Do not edit. */\n" % os.path.basename(args.src))
        handle.write("#ifndef FINDER_TEXT_%s_H\n" % args.name.upper())
        handle.write("#define FINDER_TEXT_%s_H\n\n" % args.name.upper())
        handle.write("static const char %s[] =\n" % args.name)
        for line in lines:
            emit_line(handle, line)
        if not lines:
            handle.write('    "\\n"\n')
        handle.write(";\n\n")
        handle.write("#endif\n")
    finally:
        handle.close()


if __name__ == "__main__":
    main()
