#!/bin/sh
# Run RESCAN for C: inside DOSBox-X after the host adds a file.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/dos-test.sh"
dos_begin test-rescan-dos rescan dosbox-x 90 rescan
cp "$ROOT/bin/RESCAN.EXE" "$DIR/"
dos_batch RUN RESCAN.EXE RESCAN.OUT
dos_launch emulator 'call RUN.BAT'
i=0
while [ ! -f "$DIR/READY" ] && [ "$i" -lt 600 ]; do
    if ! kill -0 "$dos_pid" 2>/dev/null; then
        break
    fi
    sleep 0.1
    i=$((i + 1))
done
if [ ! -f "$DIR/READY" ]; then
    echo "run-rescan-test: guest did not write $DIR/READY" >&2
    kill "$dos_pid" 2>/dev/null || true
    wait "$dos_pid" 2>/dev/null || true
    tail -30 "$DIR/emulator.log" >&2
    exit 1
fi
printf 'host\n' > "$DIR/HOSTNEW.TXT"
dos_wait
dos_check RUN RESCAN.OUT
if grep -q 'Drive re-scanned' "$DIR/emulator.log"; then
    echo "run-rescan-test: RESCAN wrote to the console" >&2
    exit 1
fi
