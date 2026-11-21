#!/usr/bin/env python3
"""Package the DOS launcher, UI, installer, extender, license, and welcome text.

--check-ref confirms a Git ref is the version tag and prints the release
names. It does not build or list the archive.
"""

import argparse
from pathlib import Path
import re
import tempfile
import zipfile

VERSION_RE = re.compile(
    r'^\s*#define\s+FINDER_VERSION\s+"([A-Za-z0-9][A-Za-z0-9._-]*)"\s*$',
    re.MULTILINE)


def read_version(root):
    header = (root / "src/app/types.h").read_text(encoding="ascii")
    version = VERSION_RE.search(header)
    if version is None:
        raise ValueError("cannot read FINDER_VERSION from src/app/types.h")
    return version.group(1)


def release_zip_name(version):
    return "finder-%s.zip" % version


def check_ref(root, ref):
    """Require refs/tags/v plus FINDER_VERSION. Return version, tag, zip."""
    version = read_version(root)
    tag = "v" + version
    expected = "refs/tags/" + tag
    if ref != expected:
        raise ValueError(
            "ref %s is not %s (FINDER_VERSION %s)" % (ref, expected, version))
    return version, tag, "build/" + release_zip_name(version)


def package(root):
    version = read_version(root)
    sources = [root / "bin" / name for name in
               ("FINDER.EXE", "FINDUI.EXE", "INSTALL.EXE", "CWSDPMI.EXE")]
    sources.append(root / "assets/WELCOME.TXT")
    sources.append(root / "LICENSE")
    for source in sources:
        if not source.is_file():
            raise ValueError("missing release file: %s" % source)

    output = root / "build" / release_zip_name(version)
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
    parser.add_argument(
        "--check-ref", metavar="REF",
        help="require REF to be refs/tags/v plus FINDER_VERSION "
             "and print version, tag, and zip; does not package")
    args = parser.parse_args()
    try:
        if args.check_ref is not None:
            version, tag, zip_rel = check_ref(args.root, args.check_ref)
            print("version=%s" % version)
            print("tag=%s" % tag)
            print("zip=%s" % zip_rel)
            return
        output = package(args.root)
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, "release: %s\n" % error)
    print(output)


if __name__ == "__main__":
    main()
