"""Assemble the standalone app SDK and Calculator source example."""
from pathlib import Path
import sys
import zipfile


root, dest = map(Path, sys.argv[1:])
files = {
    "finder_app.h": "sdk/finder_app.h",
    "app.mk": "sdk/app.mk",
    "README.md": "sdk/README.md",
    "package.py": "sdk/package.py",
    "dxe_unres.py": "scripts/dxe_unres.py",
    "imports.h": "src/host/app_imports.h",
    "calculator/calc.c": "src/apps/calc/calc.c",
    "calculator/calc.h": "src/apps/calc/calc.h",
    "calculator/menu.c": "src/apps/calc/menu.c",
    "calculator/MANIFEST.INI": "src/apps/calc/manifest.ini",
    "TOOLCHAIN.md": "sdk/TOOLCHAIN.md",
}
license_text = (root / "LICENSE").read_text(encoding="utf-8").partition("\n---\n")[0].strip() + "\n"
dest.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(dest, "w", zipfile.ZIP_DEFLATED) as archive:
    for name, source in files.items():
        archive.write(root / source, name)
    archive.writestr("calculator/Makefile", """APP_ID := CALC
APP_SOURCES := calc.c menu.c
APP_MANIFEST := MANIFEST.INI
APP_FILES := LICENSE.TXT
SDK_DIR ?= ..
include $(SDK_DIR)/app.mk
""")
    archive.writestr("LICENSE.TXT", license_text)
    archive.writestr("calculator/LICENSE.TXT", license_text)
