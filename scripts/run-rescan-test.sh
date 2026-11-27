#!/bin/sh
# Run RESCAN for C: inside DOSBox-X after the host adds a file.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
if ! command -v flatpak >/dev/null 2>&1 \
    || ! flatpak info com.dosbox_x.DOSBox-X >/dev/null 2>&1; then
    echo "run-rescan-test: Flatpak DOSBox-X is not installed" >&2
    exit 1
fi
mkdir -p "$ROOT/build"
DIR=$(mktemp -d "$ROOT/build/rescan-test-XXXXXX")
cp "$ROOT/bin/RESCAN.EXE" "$DIR/RESCAN.EXE"
if [ -f "$ROOT/bin/CWSDPMI.EXE" ]; then
    cp "$ROOT/bin/CWSDPMI.EXE" "$DIR/CWSDPMI.EXE"
fi
cat > "$DIR/test.conf" <<CFG
[sdl]
fullscreen=false
videodriver=dummy
output=surface
[cpu]
core=auto
cycles=max
[autoexec]
mount C "$DIR"
C:
RESCAN.EXE
exit
CFG
timeout 90 flatpak run --filesystem="$DIR" \
    --env=SDL_VIDEODRIVER=dummy --env=SDL_AUDIODRIVER=dummy \
    com.dosbox_x.DOSBox-X -conf "$DIR/test.conf" -fastlaunch -exit \
    > "$DIR/emulator.log" 2>&1 &
pid=$!
i=0
while [ ! -f "$DIR/READY" ] && [ "$i" -lt 600 ]; do
    if ! kill -0 "$pid" 2>/dev/null; then
        break
    fi
    sleep 0.1
    i=$((i + 1))
done
if [ ! -f "$DIR/READY" ]; then
    echo "run-rescan-test: guest did not write $DIR/READY" >&2
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    tail -30 "$DIR/emulator.log" >&2
    exit 1
fi
printf 'host\n' > "$DIR/HOSTNEW.TXT"
wait "$pid" || true
if [ ! -f "$DIR/RESCAN.OUT" ]; then
    echo "run-rescan-test: guest did not produce $DIR/RESCAN.OUT" >&2
    tail -30 "$DIR/emulator.log" >&2
    exit 1
fi
tr -d '\r' < "$DIR/RESCAN.OUT"
if ! tr -d '\r' < "$DIR/RESCAN.OUT" | grep -q '^RESULT OK$'; then
    echo "run-rescan-test: diagnostics in $DIR/RESCAN.OUT" >&2
    exit 1
fi
if grep -q 'Drive re-scanned' "$DIR/emulator.log"; then
    echo "run-rescan-test: RESCAN wrote to the console" >&2
    exit 1
fi
