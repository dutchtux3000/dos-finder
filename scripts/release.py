#!/usr/bin/env python3
"""Build the standalone DOS download and the FreeDOS package.

--check-ref confirms a Git ref is the version tag and prints the release
names. It does not build or list the archive.
"""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import urllib.error
import urllib.request
import zipfile

FREEDOS_ZIP = "build/FINDER.ZIP"
LSM_PATH = "FDOS/APPINFO/FINDER.LSM"
CA_URL = "https://curl.se/ca/cacert.pem"
CA_NAME = "CACERT.PEM"
RUNTIME_NAMES = ("FINDER.EXE", "FINDUI.EXE", "CWSDPMI.EXE", "HELP.ZIP", "README.TXT",
                 CA_NAME)
MODULE_NAMES = {
    "": ("NETWORK.DXE", "CURL.DXE"),
    "SND": ("WAV.DXE", "MP3.DXE", "MOD.DXE", "MIDI.DXE"),
    "VID": ("FFMPEG.DXE",),
    "PIC": ("STB.DXE", "JPEG.DXE", "TIFF.DXE", "PCX.DXE", "PCD.DXE"),
}
THIRD_PARTY_LICENSES = (
    "third_party/libjpeg/README",
    "third_party/ffmpeg-notices/COPYING.LGPLv2.1",
    "third_party/curl-8.23.0/COPYING",
    "third_party/mbedtls/LICENSE",
    "third_party/watt32/src/copyrigh.h",
)
VERSION_RE = re.compile(
    r'^\s*#define\s+FINDER_VERSION\s+"([A-Za-z0-9][A-Za-z0-9._-]*)"\s*$',
    re.MULTILINE)


def read_version(root):
    header = (root / "src/shell/types.h").read_text(encoding="ascii")
    version = VERSION_RE.search(header)
    if version is None:
        raise ValueError("cannot read FINDER_VERSION from src/shell/types.h")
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


def fetch_ca_bundle(dest):
    """Download the curl CA bundle. The zip stores it as CACERT.PEM."""
    request = urllib.request.Request(
        CA_URL, headers={"User-Agent": "dos-finder-release"})
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            data = response.read()
    except (OSError, urllib.error.URLError) as error:
        raise ValueError("cannot download %s: %s" % (CA_URL, error))
    if (b"-----BEGIN CERTIFICATE-----" not in data
            or b"-----END CERTIFICATE-----" not in data):
        raise ValueError("download from %s is not a PEM CA bundle" % CA_URL)
    dest.write_bytes(data)


def runtime_modules(root):
    paths = {}
    for folder, names in MODULE_NAMES.items():
        for name in names:
            relative = "/".join(part for part in ("MODULES", folder, name) if part)
            path = root / "bin" / relative
            if not path.is_file():
                raise ValueError("missing release file: %s" % path)
            paths[relative] = path
    for app in ("CALC.APP", "MIXER.APP", "PICTURE.APP", "EDITOR.APP",
                "VIEWER.APP", "SOUND.APP", "VIDEO.APP", "CDPLAYER.APP", "KYUSHIKI.APP"):
        for filename in ("MANIFEST.INI", "MAIN.APP"):
            relative = f"APPS/{app}/{filename}"
            path = root / "bin" / relative
            if not path.is_file():
                raise ValueError(f"missing release file: {path}")
            paths[relative] = path
    return paths

def write_freedos(root, output, sources, modules, version):
    lsm = (root / LSM_PATH).read_text(encoding="ascii")
    lsm, versions = re.subn(r"^Version:.*$", "Version: " + version, lsm,
                            flags=re.MULTILINE)
    if versions != 1:
        raise ValueError("expected one Version field in " + LSM_PATH)

    # Keep long source filenames inside an archive with a DOS-safe name.
    # Read tracked checkout files so local builds include local source edits.
    tracked = subprocess.run(
        ["git", "-C", root, "ls-files", "-z", "--deduplicate"],
        check=True, stdout=subprocess.PIPE).stdout.split(b"\0")
    # Development-only examples stay in the Git checkout.
    source_names = {os.fsdecode(name) for name in tracked
                    if name and not name.startswith(b"sdk/examples/hello/")}
    if "src/shell/types.h" not in source_names:
        raise ValueError("FreeDOS packaging requires a Git checkout of DOS Finder")
    source_names.add(LSM_PATH)

    source_zip = output.with_name("SOURCE.ZIP")
    with zipfile.ZipFile(source_zip, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name in sorted(source_names):
            archive.write(root / name, arcname=name)

    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("APPINFO/FINDER.LSM", lsm.replace("\n", "\r\n"))
        for name in RUNTIME_NAMES:
            archive.write(sources[name], arcname="PROGS/FINDER/" + name)
        for name, path in modules.items():
            archive.write(path, arcname="PROGS/FINDER/" + name)
        archive.write(sources["LICENSE"], arcname="DOC/FINDER/LICENSE")
        archive.write(source_zip, arcname="SOURCE/FINDER/SOURCE.ZIP")


def package(root):
    version = read_version(root)
    sources = {name: root / "bin" / name for name in
               ("FINDER.EXE", "FINDUI.EXE", "INSTALL.EXE", "CWSDPMI.EXE", "HELP.ZIP")}
    sources["README.TXT"] = root / "assets/README.TXT"
    modules = runtime_modules(root)
    for source in sources.values():
        if not source.is_file():
            raise ValueError("missing release file: %s" % source)

    output = root / "build" / release_zip_name(version)
    freedos = root / FREEDOS_ZIP
    output.parent.mkdir(parents=True, exist_ok=True)
    # Finish both archives before replacing earlier outputs.
    with tempfile.TemporaryDirectory(dir=output.parent, prefix="release-") as staging:
        temp = Path(staging) / output.name
        temp_freedos = Path(staging) / freedos.name
        license_file = Path(staging) / "LICENSE"
        notices = (root / "LICENSE").read_bytes().rstrip() + b"\n"
        for name in THIRD_PARTY_LICENSES:
            notices += b"\n" + name.encode("ascii") + b"\n\n"
            notices += (root / name).read_bytes().rstrip() + b"\n"
        license_file.write_bytes(notices)
        sources["LICENSE"] = license_file
        ca_file = Path(staging) / CA_NAME
        fetch_ca_bundle(ca_file)
        sources[CA_NAME] = ca_file
        with zipfile.ZipFile(temp, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for name, source in sources.items():
                archive.write(source, arcname=name)
            for name, path in modules.items():
                archive.write(path, arcname=name)
        write_freedos(root, temp_freedos, sources, modules, version)
        temp.replace(output)
        temp_freedos.replace(freedos)
    return output, freedos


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
            print("freedos_zip=%s" % FREEDOS_ZIP)
            return
        outputs = package(args.root)
    except (OSError, ValueError, subprocess.CalledProcessError, zipfile.BadZipFile) as error:
        parser.exit(1, "release: %s\n" % error)
    for output in outputs:
        print(output)


if __name__ == "__main__":
    main()
