"""Build test variants and check SDK diagnostics for unsupported image features."""

import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile


def write_fixtures(apps, host_minor):
    source = apps / "CHECK.APP"
    image = (source / "MAIN.APP").read_bytes()
    manifest = (source / "MANIFEST.INI").read_bytes()

    (section_offset,) = struct.unpack_from("<I", image, 4)
    (export_offset,) = struct.unpack_from("<I", image, 80)
    descriptor = section_offset + export_offset
    size, major, _ = struct.unpack_from("<III", image, descriptor)
    assert size == 48 and major == 1
    # shutdown ignores its argument and has no host side effects.
    (noop_hook,) = struct.unpack_from("<i", image, descriptor + 40)

    cases = (
        ("SHORT", descriptor, 12),
        ("NEWABI", descriptor + 8, host_minor + 1),
        ("INIT", 72, noop_hook),
        ("FINI", 76, noop_hook),
    )
    for name, offset, value in cases:
        bundle = apps / f"{name}.APP"
        bundle.mkdir(exist_ok=True)
        changed = bytearray(image)
        struct.pack_into("<i", changed, offset, value)
        (bundle / "MAIN.APP").write_bytes(changed)
        (bundle / "MANIFEST.INI").write_bytes(manifest)
        (bundle / "DEMO.TXT").write_bytes(b"A")


def check_image_policy(root, apps):
    toolchain = root / "tools/djgpp"
    djdir = toolchain / "i586-pc-msdosdjgpp"
    env = os.environ.copy()
    env["DJDIR"] = str(djdir)
    env["PATH"] = os.pathsep.join(map(str, (djdir / "bin", toolchain / "bin", env["PATH"])))

    cases = (
        ("IMPORT", "imports are not allowed: _puts"),
        ("INIT", "declares an image hook"),
        ("FINI", "declares an image hook"),
    )
    with tempfile.TemporaryDirectory() as work:
        image = Path(work) / "check.DXE"
        for app, diagnostic in cases:
            shutil.copyfile(apps / f"{app}.APP/MAIN.APP", image)
            result = subprocess.run(
                [sys.executable, root / "scripts/dxe_unres.py", "--dxe3gen",
                 djdir / "bin/dxe3gen", "--dxe", image, "--export", "_finder_app_v1",
                 "--host-exports", root / "src/host/app_imports.h", "--app"],
                env=env, capture_output=True, text=True,
            )
            if result.returncode == 0 or diagnostic not in result.stderr:
                sys.exit(f"{app}: expected {diagnostic!r}\n{result.stderr}")
            print(f"{app}: {diagnostic}")



if __name__ == "__main__":
    root, apps = map(Path, sys.argv[1:])
    header = (root / "sdk/finder_app.h").read_text()
    host_minor = re.search(r"^#define DF_APP_ABI_MINOR (\d+)u$", header, re.MULTILINE)
    if not host_minor:
        sys.exit("Cannot read the host ABI minor from finder_app.h")
    write_fixtures(apps, int(host_minor[1]))
    check_image_policy(root, apps)
