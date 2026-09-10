#!/bin/sh
# Fetch pinned MGRX 1.5.1 and extract to third_party/mgrx-1.5.1/.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)

DESTDIR=$ROOT/third_party/mgrx-1.5.1
TARBALL=$ROOT/third_party/dist/mgrx151.tar.gz

set -- $(awk '$1 == "mgrx" { print $2, $3, $4, $5 }' "$ROOT/scripts/pins.txt")
URL=$1 SIZE=$2 MD5=$3 SHA256=$4

"$ROOT/scripts/fetch.sh" "$TARBALL" "$URL" "$SIZE" "$MD5" "$SHA256"

if [ -f "$DESTDIR/makedefs.grx" ]; then
    echo "fetch-mgrx: $DESTDIR already extracted"
    exit 0
fi

mkdir -p "$ROOT/third_party"
rm -rf "$DESTDIR" "$ROOT/third_party/mgrx151"
tar -xzf "$TARBALL" -C "$ROOT/third_party"
if [ ! -d "$ROOT/third_party/mgrx151" ]; then
    echo "fetch-mgrx: tarball did not contain mgrx151/" >&2
    exit 1
fi
mv "$ROOT/third_party/mgrx151" "$DESTDIR"
echo "fetch-mgrx: extracted $DESTDIR"
