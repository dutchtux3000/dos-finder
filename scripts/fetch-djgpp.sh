#!/bin/sh
# Fetch pinned Linux→DJGPP gcc 12.2.0 into tools/djgpp/.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
TARBALL=$ROOT/tools/dist/djgpp-linux64-gcc1220.tar.bz2
CC=$ROOT/tools/djgpp/bin/i586-pc-msdosdjgpp-gcc

set -- $(awk '$1 == "djgpp" { print $2, $3, $4, $5 }' "$ROOT/scripts/pins.txt")
URL=$1 SIZE=$2 MD5=$3 SHA256=$4

"$ROOT/scripts/fetch.sh" "$TARBALL" "$URL" "$SIZE" "$MD5" "$SHA256"

if [ -x "$CC" ]; then
    ver=$("$CC" -dumpversion || true)
    if [ "$ver" = "12.2.0" ]; then
        echo "fetch-djgpp: $CC already 12.2.0"
        exit 0
    fi
    echo "fetch-djgpp: existing compiler is '$ver', re-extracting" >&2
    rm -rf "$ROOT/tools/djgpp"
fi

mkdir -p "$ROOT/tools"
tar -xjf "$TARBALL" -C "$ROOT/tools"
if [ ! -x "$CC" ]; then
    echo "fetch-djgpp: expected $CC after extract" >&2
    exit 1
fi
ver=$("$CC" -dumpversion)
if [ "$ver" != "12.2.0" ]; then
    echo "fetch-djgpp: -dumpversion is '$ver', want 12.2.0" >&2
    exit 1
fi
echo "fetch-djgpp: $CC ($ver)"
