#!/bin/sh
# Native DJGPP/LFN filesystem regression without starting Finder or graphics.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/dos-test.sh"
dos_begin test-zip-lfn lfn dosbox-x 120 zip-lfn
cp "$ROOT/bin/ziplfn.exe" "$DIR/ZIPLFN.EXE"
python3 - "$DIR" <<'PY'
import sys
import zipfile
from pathlib import Path
root = Path(sys.argv[1])
(root / 'DEST').mkdir()
for i in range(10):
    sub = root / 'SOURCE' / f'D{i:02d}'
    (sub / 'EMPTY').mkdir(parents=True)
    for j in range(26):
        name = f'F{i*26+j:04d}.DAT'
        (sub / name).write_bytes(name.encode() + b'\x00\x1a\xff' + bytes(range(256)) * (1 + j % 8))
(root / 'SOURCE/D00/DEEP').mkdir()
(root / 'SOURCE/D00/DEEP/TEST.TXT').write_bytes(b'deep')
(root / 'SOURCE/ZERO.BIN').touch()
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
dos_config='[dos]
ver=7.1
lfn=true'
dos_batch RUN ZIPLFN.EXE LFNTEST.OUT
dos_batch SHORT 'ZIPLFN.EXE --short' SFNTEST.OUT
# Keep both transfers in one DOS session. Observe the second batch to
# attribute a hang to the correct mode, even if it never writes a report.
dos_launch emulator 'call RUN.BAT' 'set LFN=n' 'call SHORT.BAT'
while [ ! -f "$DIR/SHORT.STA" ] && kill -0 "$dos_pid" 2>/dev/null; do
    sleep 0.1
done
if [ -f "$DIR/SHORT.STA" ]; then
    dos_mode=short
    short_start=$(date +%s%N)
fi
dos_wait
dos_mode=lfn
dos_check RUN LFNTEST.OUT
python3 - "$DIR" <<'PY'
from pathlib import Path
import sys

def tree(root):
    result = {}
    for path in root.rglob('*'):
        if path.name.startswith('.DBLOCALFILE_ATR_'):
            continue
        name = str(path.relative_to(root)).upper()
        if name in result:
            sys.exit(f'Duplicate DOS name: {name}')
        result[name] = path.read_bytes() if path.is_file() else None
    return result

root = Path(sys.argv[1])
expected = tree(root / 'SOURCE')
actual = tree(root / 'DEST/SOURCE')
if len(expected) != 283:
    sys.exit(f'Source tree changed: {len(expected)} entries, expected 283')
for name in sorted(expected.keys() | actual.keys()):
    if name not in actual:
        sys.exit(f'Recursive copy missing {name}')
    if name not in expected:
        sys.exit(f'Recursive copy added {name}')
    if actual[name] != expected[name]:
        sys.exit(f'Recursive copy changed {name}')
PY
dos_next short "${short_start:-}"
dos_check SHORT SFNTEST.OUT
