#!/bin/sh
# Run a native DOS test in an isolated headless DOSBox-X guest.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
EXE=${1:-PLATTEST.EXE}
RESULT=${2:-BACKEND.OUT}
ARGS=${3:-}
COMPANION=${4:-}
shift "$(( $# < 4 ? $# : 4 ))"
. "$ROOT/scripts/dos-test.sh"
dos_begin platform "${EXE%.EXE}${ARGS:+-$ARGS}" dosbox-x "${DOS_PLATFORM_TIMEOUT:-45}" platform
cp "$ROOT/bin/$EXE" "$DIR/$EXE"
if [ -n "$COMPANION" ]; then
    cp "$COMPANION" "$DIR/"
fi
for fixture in "$@"; do
    cp -R "$fixture" "$DIR/"
done
CD_MOUNT=
if [ "${DOS_TEST_MOUNT_CD:-0}" = 1 ]; then
    test -f "$DIR/AUDIO.CUE"
    CD_MOUNT="imgmount D \"$DIR/AUDIO.CUE\" -t iso"
elif [ "${DOS_TEST_MOUNT_CD:-0}" = directory ]; then
    test -d "$DIR/CDROM"
    CD_MOUNT="mount D \"$DIR/CDROM\" -t cdrom"
fi
if [ "$EXE" = PICAPP.EXE ]; then
    dos_config='[dosbox]
memsize=64'
fi
dos_batch RUN "$EXE $ARGS" "$RESULT"
dos_launch emulator 'call RUN.BAT'
dos_wait
dos_check RUN "$RESULT"
