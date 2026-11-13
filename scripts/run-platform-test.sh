#!/bin/sh
# Native DPMI and mocked interrupt-transport checks without graphics.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
EXE=${1:-PLATTEST.EXE}
RESULT=${2:-BACKEND.OUT}
ARGS=${3:-}
COMPANION=${4:-}
if ! command -v flatpak >/dev/null 2>&1 \
    || ! flatpak info com.dosbox_x.DOSBox-X >/dev/null 2>&1; then
    echo "run-platform-test: Flatpak DOSBox-X is not installed" >&2
    exit 1
fi
mkdir -p "$ROOT/build"
DIR=$(mktemp -d "$ROOT/build/platform-test-XXXXXX")
cp "$ROOT/bin/$EXE" "$DIR/$EXE"
if [ -n "$COMPANION" ]; then
    cp "$COMPANION" "$DIR/"
fi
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
$EXE $ARGS
exit
CFG
timeout 45 flatpak run --filesystem="$DIR" \
    --env=SDL_VIDEODRIVER=dummy --env=SDL_AUDIODRIVER=dummy \
    com.dosbox_x.DOSBox-X -conf "$DIR/test.conf" -fastlaunch -exit \
    > "$DIR/emulator.log" 2>&1 || true
if [ ! -f "$DIR/$RESULT" ]; then
    echo "run-platform-test: guest did not produce $DIR/$RESULT" >&2
    tail -30 "$DIR/emulator.log" >&2
    exit 1
fi
tr -d '\r' < "$DIR/$RESULT"
if ! tr -d '\r' < "$DIR/$RESULT" | grep -q '^RESULT OK$'; then
    echo "run-platform-test: diagnostics in $DIR/$RESULT" >&2
    exit 1
fi
