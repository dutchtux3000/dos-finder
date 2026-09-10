#!/bin/sh
# Fetch CWSDPMI r7 and copy CWSDPMI.EXE to bin/.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
ZIP=$ROOT/tools/dist/csdpmi7b.zip
OUT=$ROOT/bin/CWSDPMI.EXE

PRIMARY=$(awk '$1 == "cwsdpmi" { print $2 }' "$ROOT/scripts/pins.txt")
set -- $(awk '$1 == "cwsdpmi" { print $2, $3, $4, $5 }' "$ROOT/scripts/pins.txt")
URL=$1 SIZE=$2 MD5=$3 SHA256=$4

MIRROR=https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/util/system/cwsdpmi/csdpmi7b.zip

if ! "$ROOT/scripts/fetch.sh" "$ZIP" "$URL" "$SIZE" "$MD5" "$SHA256"; then
    echo "fetch-cwsdpmi: primary failed ($PRIMARY), trying ibiblio mirror" >&2
    "$ROOT/scripts/fetch.sh" "$ZIP" "$MIRROR" "$SIZE" "$MD5" "$SHA256"
fi

mkdir -p "$ROOT/bin" "$ROOT/build/cwsdpmi-unpack"
rm -rf "$ROOT/build/cwsdpmi-unpack"
mkdir -p "$ROOT/build/cwsdpmi-unpack"
unzip -o -q "$ZIP" -d "$ROOT/build/cwsdpmi-unpack"

found=$(find "$ROOT/build/cwsdpmi-unpack" -iname 'cwsdpmi.exe' | head -n 1)
if [ -z "$found" ]; then
    echo "fetch-cwsdpmi: CWSDPMI.EXE not in zip" >&2
    exit 1
fi
cp "$found" "$OUT"
# Keep a copy under tools for bundling
mkdir -p "$ROOT/tools/cwsdpmi"
cp "$found" "$ROOT/tools/cwsdpmi/CWSDPMI.EXE"
echo "fetch-cwsdpmi: $OUT"
