#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/dos-test.sh"
dos_begin test-video-dos video dosbox-x 120 video
mkdir -p "$DIR/MODULES/VID"
cp "$ROOT/build/video-probe/dos/FFMPEG.DXE" "$DIR/MODULES/VID/"
cp "$ROOT/build/video-probe/dos/VIDTEST.EXE" "$DIR/"
python3 "$ROOT/tests/video/prepare_dos.py" "$DIR"
dos_config='[dosbox]
memsize=32'
dos_batch RUN VIDTEST.EXE VIDEO.OUT
dos_launch emulator 'call RUN.BAT'
dos_wait
dos_check RUN VIDEO.OUT
