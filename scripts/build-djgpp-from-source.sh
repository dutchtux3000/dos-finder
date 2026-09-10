#!/bin/sh
# OPTIONAL fallback: build the DJGPP cross compiler from source.
# Default bootstrap uses the pinned prebuilt tarball (fetch-djgpp.sh).
# This path takes hours and needs extra host libs (gmp/mpfr/mpc).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PREFIX=${DJGPP_PREFIX:-$ROOT/tools/djgpp}
SRC=$ROOT/tools/dist/build-djgpp

echo "build-djgpp-from-source: optional fallback, not the default bootstrap" >&2
echo "See https://github.com/andrewwutw/build-djgpp" >&2

if [ ! -d "$SRC/.git" ]; then
    mkdir -p "$ROOT/tools/dist"
    git clone --depth 1 https://github.com/andrewwutw/build-djgpp.git "$SRC"
fi

cd "$SRC"
DJGPP_PREFIX=$PREFIX ./build-djgpp.sh 12.2.0
echo "build-djgpp-from-source: $PREFIX/bin/i586-pc-msdosdjgpp-gcc"
