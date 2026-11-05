#!/bin/sh
# Native DJGPP/LFN filesystem regression without starting Finder or graphics.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
if ! command -v flatpak >/dev/null 2>&1 \
    || ! flatpak info com.dosbox_x.DOSBox-X >/dev/null 2>&1; then
    echo "run-zip-lfn-test: Flatpak DOSBox-X is not installed" >&2
    exit 1
fi
mkdir -p "$ROOT/build"
DIR=$(mktemp -d "$ROOT/build/zip-lfn-test-XXXXXX")
cp "$ROOT/bin/ziplfn.exe" "$DIR/ZIPLFN.EXE"
if [ -f "$ROOT/bin/CWSDPMI.EXE" ]; then
    cp "$ROOT/bin/CWSDPMI.EXE" "$DIR/CWSDPMI.EXE"
fi
python3 - "$DIR" <<'PY'
import sys
import zipfile
from pathlib import Path
root = Path(sys.argv[1])
with zipfile.ZipFile(root / 'Long archive filename.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    for name, size in [('Long text filename.txt', 20),
                       ('Long image filename with many characters.bmp', 70000),
                       ('Nested long folder/Another long filename.txt', 257)]:
        archive.writestr(name, bytes(97 + i % 26 for i in range(size)))
    archive.writestr('Empty long folder/', b'')
PY
cat > "$DIR/test.conf" <<CFG
[sdl]
fullscreen=false
videodriver=dummy
output=surface
[cpu]
core=auto
cycles=max
[dos]
ver=7.1
lfn=true
[autoexec]
mount C "$DIR"
C:
ZIPLFN.EXE
exit
CFG
# Flatpak cannot see host /tmp. Mount only this generated test directory.
timeout 45 flatpak run --filesystem="$DIR" \
    --env=SDL_VIDEODRIVER=dummy --env=SDL_AUDIODRIVER=dummy \
    com.dosbox_x.DOSBox-X -conf "$DIR/test.conf" -fastlaunch -exit \
    > "$DIR/emulator.log" 2>&1 || true
if [ ! -f "$DIR/LFNTEST.OUT" ]; then
    echo "run-zip-lfn-test: guest did not produce $DIR/LFNTEST.OUT" >&2
    tail -30 "$DIR/emulator.log" >&2
    exit 1
fi
tr -d '\r' < "$DIR/LFNTEST.OUT"
if ! tr -d '\r' < "$DIR/LFNTEST.OUT" | grep -q '^RESULT OK$'; then
    echo "run-zip-lfn-test: diagnostics in $DIR/LFNTEST.LOG" >&2
    exit 1
fi
