#!/bin/sh
# Build MGRX 1.5.1 for Linux X11 → third_party/mgrx-1.5.1/lib/unix/libmgrxX.a
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
SRC=$ROOT/third_party/mgrx-1.5.1/src
LIB=$ROOT/third_party/mgrx-1.5.1/lib/unix/libmgrxX.a

if [ ! -d "$SRC" ]; then
    echo "build-mgrx-x11: MGRX source missing (run fetch-mgrx.sh)" >&2
    exit 1
fi

if ! pkg-config --exists x11; then
    echo "build-mgrx-x11: libX11 headers missing (pkg-config x11)" >&2
    exit 1
fi

make -C "$SRC" -f makefile.x11
if [ ! -f "$LIB" ]; then
    echo "build-mgrx-x11: expected $LIB" >&2
    exit 1
fi
echo "build-mgrx-x11: $LIB"
