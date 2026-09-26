#!/bin/sh
# Fetch pinned Linux→DJGPP gcc 12.2.0 into tools/djgpp/.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
TARBALL=$ROOT/tools/dist/djgpp-linux64-gcc1220.tar.bz2
CC=$ROOT/tools/djgpp/bin/i586-pc-msdosdjgpp-gcc

set -- $(awk '$1 == "djgpp" { print $2, $3, $4, $5 }' "$ROOT/scripts/pins.txt")
URL=$1 SIZE=$2 MD5=$3 SHA256=$4

# Pinned binutils ar/ranlib are linked against the flex runtime (libfl.so.2).
check_libfl() {
    ar=$ROOT/tools/djgpp/bin/i586-pc-msdosdjgpp-ar
    if [ ! -x "$ar" ]; then
        return 0
    fi
    if ldd "$ar" 2>/dev/null | grep -q 'libfl\.so\.2 => not found'; then
        echo "fetch-djgpp: $ar needs libfl.so.2 (flex runtime), which is not installed." >&2
        echo "fetch-djgpp: install it, then rerun make bootstrap-djgpp:" >&2
        echo "fetch-djgpp:   Debian/Ubuntu: sudo apt-get install libfl2" >&2
        echo "fetch-djgpp:   Fedora:        sudo dnf install libfl2" >&2
        exit 1
    fi
}

"$ROOT/scripts/fetch.sh" "$TARBALL" "$URL" "$SIZE" "$MD5" "$SHA256"

if [ -x "$CC" ]; then
    ver=$("$CC" -dumpversion || true)
    if [ "$ver" = "12.2.0" ]; then
        check_libfl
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
check_libfl
echo "fetch-djgpp: $CC ($ver)"
