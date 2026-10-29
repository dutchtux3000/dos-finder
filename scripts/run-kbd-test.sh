#!/bin/sh
# Run bin/KBDTEST.EXE under DOSBox Staging and check KBD.OUT.
# The work directory stays under the repo. Flatpak does not see the
# host /tmp, so a conf or mount there never reaches the guest.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
EXE=$ROOT/bin/KBDTEST.EXE
CWS=$ROOT/bin/CWSDPMI.EXE
DIR=$ROOT/build/kbd-test
CONF=$DIR/kbd.conf
OUT=$DIR/KBD.OUT
LOG=$DIR/dosbox.log

if [ ! -f "$EXE" ]; then
    echo "run-kbd-test: missing $EXE" >&2
    exit 1
fi
if ! command -v flatpak >/dev/null 2>&1 \
    || ! flatpak info io.github.dosbox-staging >/dev/null 2>&1; then
    echo "run-kbd-test: DOSBox Staging is not installed" >&2
    exit 1
fi

rm -rf "$DIR"
mkdir -p "$DIR"
cp "$EXE" "$DIR/KBDTEST.EXE"
if [ -f "$CWS" ]; then
    cp "$CWS" "$DIR/CWSDPMI.EXE"
fi
printf '%s\r\n' \
    '@echo off' \
    'echo RAN>C:\RAN.TXT' \
    'KBDTEST.EXE' \
    'echo DONE>C:\DONE.TXT' > "$DIR/GO.BAT"

cat > "$CONF" <<EOF
[sdl]
fullscreen=false
[dosbox]
startup_verbosity=quiet
[cpu]
core=auto
cpu_cycles=max
[autoexec]
mount C $DIR
C:
GO.BAT
exit
EOF

# Same sandbox access as scripts/run-dosbox.sh. Without dri the window
# can sit in video init and never reach autoexec.
timeout 90 flatpak run --filesystem=host \
    --socket=wayland --socket=x11 --socket=fallback-x11 \
    --share=ipc --device=dri \
    io.github.dosbox-staging \
    --noprimaryconf --nolocalconf --conf "$CONF" \
    >"$LOG" 2>&1 || true

if [ ! -f "$OUT" ]; then
    echo "run-kbd-test: no $OUT" >&2
    echo "run-kbd-test: ran=$([ -f "$DIR/RAN.TXT" ] && echo yes || echo no) done=$([ -f "$DIR/DONE.TXT" ] && echo yes || echo no)" >&2
    if [ -f "$LOG" ]; then
        tail -40 "$LOG" >&2
    fi
    exit 1
fi
tr -d '\r' < "$OUT"
if ! tr -d '\r' < "$OUT" | grep -q '^RESULT OK$'; then
    echo "run-kbd-test: failed" >&2
    exit 1
fi
