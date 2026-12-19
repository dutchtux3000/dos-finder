#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/dos-test.sh"
dos_begin test-power-dos safe dosbox-x 45 power

for mode in safe flush reboot; do
    if [ "$mode" != safe ]; then dos_next "$mode"; fi
    guest="$DIR/$mode"
    mkdir "$guest"
    cp "$ROOT/bin/CWSDPMI.EXE" "$ROOT/bin/PWRTEST.EXE" "$guest/"
    cp "$ROOT/build/power-test/FINDUI.EXE" "$guest/"
    touch "$guest/FDAPM.COM"
    dos_batch RUN PWRTEST.EXE POWER.OUT
    dos_launch "$mode" "set POWER_TEST=$mode" 'call RUN.BAT'
    dos_wait
    dos_check RUN POWER.OUT
done
