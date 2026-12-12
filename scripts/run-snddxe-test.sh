#!/bin/sh
# Load the sound DXEs under DOSBox-X and check that their pages return.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/dos-test.sh"
dos_begin test-snddxe sound dosbox-x 45 snddxe
test -d "$ROOT/bin/MODULES/SND"
cp "$ROOT/bin/SNDTEST.EXE" "$DIR/"
cp -a "$ROOT/bin/MODULES" "$DIR/"
cp "$ROOT/tests/audio/tone.mp3" "$DIR/TONE.MP3"
dos_batch RUN SNDTEST.EXE SNDDXE.OUT
dos_launch emulator 'call RUN.BAT'
dos_wait
dos_check RUN SNDDXE.OUT
