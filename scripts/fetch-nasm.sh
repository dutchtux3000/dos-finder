#!/bin/sh
# Build the host assembler for Watt-32. The doctor only checks existing tools.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
version=2.16.03
nasm=$root/tools/nasm/bin/nasm
archive=$root/tools/dist/nasm-$version.tar.xz

check_version() {
    output=$("$1" -v 2>/dev/null) || return 1
    case "$output" in
        "NASM version "*)
            actual=${output#NASM version }
            actual=${actual%% *}
            [ -n "$actual" ] && [ "$actual" = "${2:-$actual}" ] ;;
        *) return 1 ;;
    esac
}

if [ -n "${W32_NASM_:-}" ]; then
    # Never overwrite an explicitly selected host tool.
    check_version "$W32_NASM_" || {
        echo "fetch-nasm: invalid W32_NASM_ executable: $W32_NASM_" >&2
        exit 1
    }
    exit 0
fi

if [ "${1:-}" = --check ]; then
    check_version "$nasm" "$version"
    exit
fi

set -- $("$root/scripts/pin-lookup.sh" nasm)
"$root/scripts/fetch.sh" "$archive" "$@"
if check_version "$nasm" "$version"; then
    echo "fetch-nasm: $nasm already $version"
    exit 0
fi

stage=$(mktemp -d "$root/tools/nasm-build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
tar -xJf "$archive" --strip-components=1 -C "$stage"
(
    cd "$stage"
    ./configure
    make -j4 nasm
)
check_version "$stage/nasm" "$version" || {
    echo "fetch-nasm: expected NASM $version after build" >&2
    exit 1
}
mkdir -p "$root/tools/nasm/bin"
cp "$stage/LICENSE" "$root/tools/nasm/LICENSE"
mv -f "$stage/nasm" "$nasm"
echo "fetch-nasm: $nasm ($version)"
