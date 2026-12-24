#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/dos-test.sh"
dos_begin test-video-audio-dos audio dosbox-x 120 video-audio
cp "$ROOT/build/video-probe/dos/AUDPROBE.EXE" "$DIR/"
python3 -B "$ROOT/tests/video/audio_cases.py" "$DIR"
dos_config='[dosbox]
memsize=32'
dos_batch RUN 'AUDPROBE.EXE --check > AUDIO.OUT' AUDIO.OUT
dos_launch emulator 'call RUN.BAT'
dos_wait
dos_check RUN AUDIO.OUT
