#!/usr/bin/env python3
"""Package the DOS launcher, UI, installer, extender, license, and welcome text."""

import argparse
from pathlib import Path
import re
import tempfile
import zipfile


def package(root):
    header = (root / "src/app/types.h").read_text(encoding="ascii")
    version = re.search(
        r'^\s*#define\s+FINDER_VERSION\s+"([A-Za-z0-9][A-Za-z0-9._-]*)"\s*$',
        header, re.MULTILINE)
    if version is None:
        raise ValueError("cannot read FINDER_VERSION from src/app/types.h")
    sources = [root / "bin" / name for name in
               ("FINDER.EXE", "FINDUI.EXE", "INSTALL.EXE", "CWSDPMI.EXE")]
    sources.append(root / "assets/WELCOME.TXT")
    sources.append(root / "LICENSE")
    for source in sources:
        if not source.is_file():
            raise ValueError("missing release file: %s" % source)

    output = root / "build" / ("finder-%s.zip" % version.group(1))
    output.parent.mkdir(parents=True, exist_ok=True)
    # Publish only a complete archive, preserving an earlier zip on failure.
    with tempfile.TemporaryDirectory(dir=output.parent, prefix="release-") as staging:
        temp = Path(staging) / output.name
        with zipfile.ZipFile(temp, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for source in sources:
                archive.write(source, arcname=source.name)
        temp.replace(output)
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path,
                        default=Path(__file__).resolve().parent.parent)
    args = parser.parse_args()
    try:
        output = package(args.root)
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, "release: %s\n" % error)
    print(output)


if __name__ == "__main__":
    main()
