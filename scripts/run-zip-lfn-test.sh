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
(root / 'MEMDIR').mkdir()
with zipfile.ZipFile(root / 'MEMLIST.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    for i in range(260):
        name = f'F{i:04d}.TXT'
        (root / 'MEMDIR' / name).write_bytes(b'x')
        archive.writestr(name, b'x')
with zipfile.ZipFile(root / 'READIN.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    archive.writestr('BIG.TXT', b'x' * 131072)
    archive.writestr('EMPTY.TXT', b'')
with zipfile.ZipFile(root / 'MEMLONG.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    for i in range(260):
        archive.writestr('x' * 160 + f'F{i:04d}.TXT', b'x')
with zipfile.ZipFile(root / 'Long archive filename.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    for name, size in [('Long text filename.txt', 20),
                       ('Long image filename with many characters.bmp', 70000),
                       ('Nested long folder/Another long filename.txt', 257)]:
        archive.writestr(name, bytes(97 + i % 26 for i in range(size)))
    archive.writestr('Empty long folder/', b'')
with zipfile.ZipFile(root / 'WIDE.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    for name, size in [('x' * 300 + '.txt', 20), ('x' * 299 + 'y.txt', 257)]:
        archive.writestr(name, bytes(97 + i % 26 for i in range(size)))
with zipfile.ZipFile(root / 'DRAG.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    for name, size in [('A selected folder/' + 'x' * 300 + '.txt', 20),
                       ('A selected folder/' + 'x' * 299 + 'y.txt', 257),
                       ('Unselected.txt', 32)]:
        archive.writestr(name, bytes(97 + i % 26 for i in range(size)))
with zipfile.ZipFile(root / 'SFN.ZIP', 'w', zipfile.ZIP_DEFLATED) as archive:
    for name, size in [('Long filename.txt', 20), ('Long filenames.txt', 257),
                       ('LONG_FIL.TXT', 31), ('Long folder/Long child.txt', 64)]:
        archive.writestr(name, bytes(97 + i % 26 for i in range(size)))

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
set LFN=n
ZIPLFN.EXE --short
exit
CFG
# Flatpak cannot see host /tmp. Mount only this generated test directory.
timeout 45 flatpak run --filesystem="$DIR" \
    --env=SDL_VIDEODRIVER=dummy --env=SDL_AUDIODRIVER=dummy \
    com.dosbox_x.DOSBox-X -conf "$DIR/test.conf" -fastlaunch -exit \
    > "$DIR/emulator.log" 2>&1 || true
for REPORT in LFNTEST SFNTEST; do
    if [ ! -f "$DIR/$REPORT.OUT" ]; then
        echo "run-zip-lfn-test: guest did not produce $DIR/$REPORT.OUT" >&2
        tail -30 "$DIR/emulator.log" >&2
        exit 1
    fi
    tr -d '\r' < "$DIR/$REPORT.OUT"
    if ! tr -d '\r' < "$DIR/$REPORT.OUT" | grep -q '^RESULT OK$'; then
        echo "run-zip-lfn-test: diagnostics in $DIR/$REPORT.LOG" >&2
        exit 1
    fi
done
