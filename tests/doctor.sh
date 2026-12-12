#!/bin/sh
# Check the local prerequisites without bootstrapping or starting a guest.
set -u
cd "$(dirname "$0")/.." || exit 1
. scripts/ne2000-driver.sh
failed=0

check() {
    label=$1
    shift
    if "$@" >/dev/null 2>&1; then
        printf 'OK    %s\n' "$label"
    else
        printf 'FAIL  %s\n' "$label"
        failed=1
    fi
}

printf 'Host and Linux tests\n'
for tool in python3 cmake patch unzip; do
    check "$tool" command -v "$tool"
done
check "Python zlib" python3 -c 'import zlib'
check "Host compiler, X11 and ALSA development files" \
    ${CC:-cc} -x c - -o /dev/null -lX11 -lasound <<'C'
#include <X11/Xlib.h>
#include <alsa/asoundlib.h>
int main(void) { return 0; }
C
check "MGRX X11 library (make bootstrap)" test -s third_party/mgrx-1.5.1/lib/unix/libmgrxX.a

printf 'DOS tests\n'
check "NASM for rebuilding Watt-32 (make bootstrap-djgpp)" scripts/fetch-nasm.sh --check
for tool in timeout flatpak; do
    check "$tool" command -v "$tool"
done
prefix=tools/djgpp/bin/i586-pc-msdosdjgpp-
check "DJGPP GCC 12.2.0 (make bootstrap-djgpp)" \
    test "$("${prefix}gcc" -dumpversion 2>/dev/null)" = 12.2.0
for tool in ar ranlib as objcopy; do
    check "DJGPP $tool" "${prefix}$tool" --version
done
check "MGRX DOS library (make bootstrap-djgpp)" test -s third_party/mgrx-1.5.1/lib/dj2/libmgrx.a
check "CWSDPMI (make bootstrap-djgpp)" test -s bin/CWSDPMI.EXE
for app in com.dosbox_x.DOSBox-X io.github.dosbox-staging; do
    check "$app" flatpak info "$app"
done
check "Display environment for test-kbd" test -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}"

printf 'Local FTP fixture\n'
check "OpenSSL" openssl version
check "pyftpdlib and pyOpenSSL" python3 -c 'from pyftpdlib.handlers import TLS_FTPHandler; import OpenSSL'
driver=${FTP_PACKET_DRIVER:-$(ne2000_package dosroot/C/driver || true)}
check "NE2000 driver in dosroot/C/driver or FTP_PACKET_DRIVER" test -s "$driver"
exit "$failed"
