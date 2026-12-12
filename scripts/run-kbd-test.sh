#!/bin/sh
# Run bin/KBDTEST.EXE under DOSBox Staging and check KBD.OUT.
# The work directory stays under the repo. Flatpak does not see the
# host /tmp, so a conf or mount there never reaches the guest.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/dos-test.sh"
dos_begin test-kbd keyboard staging-display 90 kbd
cp "$ROOT/bin/KBDTEST.EXE" "$DIR/"
dos_config='[cpu]
core=auto
cpu_cycles=max'
dos_batch RUN KBDTEST.EXE KBD.OUT
dos_launch emulator 'call RUN.BAT'
dos_wait
dos_check RUN KBD.OUT
