#!/bin/sh
# Local-only FTP and FTPS tests with the actual Finder transport in a DOS guest.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$root/scripts/ne2000-driver.sh"
packet_driver=${FTP_PACKET_DRIVER:-$(ne2000_package "$root/dosroot/C/driver" || true)}
if [ -z "$packet_driver" ]; then
    echo "run-ftp-test: put ne2000.zip or NE2000.COM in dosroot/C/driver" >&2
    exit 1
fi
python3 -c 'from pyftpdlib.handlers import TLS_FTPHandler' >/dev/null
dir=$(mktemp -d "$root/build/ftp-test.XXXXXX")
guest=$dir/guest
server=$dir/server
mkdir -p "$guest" "$server/Sub dir/empty"
cp "$root/bin/FTPTEST.EXE" "$root/bin/CWSDPMI.EXE" "$guest"
if ! ne2000_stage "$packet_driver" "$guest/NE2000.COM"; then
    echo "run-ftp-test: cannot read NE2000.COM from $packet_driver" >&2
    exit 1
fi
ln -s /dev/urandom "$guest/FINDRNG.BIN"
printf 'my_ip = dhcp\r\nhosts = C:\\HOSTS\r\n' > "$guest/WATTCP.CFG"
printf '10.0.2.2 ftp-test.invalid\r\n' > "$guest/HOSTS"
printf 'Finder DOS FTPS\000binary\032test\377\r\n' > "$server/Sub dir/probe #.bin"
python3 - "$server/Sub dir" <<'PY'
from pathlib import Path
import os
import sys
import time

old_file = Path(sys.argv[1]) / ("F" * 251 + ".bin")
old_file.write_bytes(b"Long remote filename\n")
old_time = time.mktime((2020, 2, 12, 12, 0, 0, 0, 0, -1))
os.utime(old_file, (old_time, old_time))
PY
touch "$server/Sub dir/remove.bin"
openssl req -new -newkey rsa:2048 -x509 -sha256 -nodes -days 2 \
    -subj /CN=10.0.2.2 -addext subjectAltName=IP:10.0.2.2 \
    -keyout "$dir/server.key" -out "$guest/CACERT.PEM" > "$dir/cert.log" 2>&1
cp "$guest/CACERT.PEM" "$dir/server.pem"
python3 "$root/tests/ftp_fixture.py" "$dir" > "$dir/server.log" 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
i=0
until [ -f "$dir/server.ready" ]; do
    if ! kill -0 "$pid" 2>/dev/null || [ "$i" -ge 50 ]; then
        cat "$dir/server.log" >&2
        exit 1
    fi
    i=$((i + 1))
    sleep .1
done
run_guest() {
    mode=$1
    driver=
    entropy='SET FINDER_ENTROPY=HOST'
    if [ "$mode" != offline ]; then driver='NE2000 0x60 3 0x300 > DRIVER.TXT'; fi
    case $mode in plain|noentropy) entropy= ;; esac
    cat > "$dir/finder.conf" <<CONF
[dosbox]
startup_verbosity=quiet
[ethernet]
ne2000=on
[autoexec]
mount C $guest
C:
$driver
$entropy
FTPTEST $mode > RESULT.TXT
exit
CONF
    timeout 45 flatpak run --filesystem="$dir" \
        --env=SDL_VIDEODRIVER=dummy --env=SDL_AUDIODRIVER=dummy \
        io.github.dosbox-staging --noprimaryconf --nolocalconf --conf "$dir/finder.conf" \
        > "$dir/$mode.log" 2>&1
    tr -d '\r' < "$guest/RESULT.TXT" | tee "$dir/$mode.result"
}
run_guest network
grep -q '^NETWORK DHCP OK$' "$dir/network.result"
test "$(grep -Fc 'Watt-32 startup: error 0 (ok)' "$guest/NETINFO.LOG")" -eq 1
test "$(grep -Fc 'Watt-32 network info: MAC available, IP set, gateway set, DNS servers' "$guest/NETINFO.LOG")" -eq 2
cp "$guest/WATTCP.CFG" "$dir/dhcp.cfg"
printf '%s\r\n' 'my_ip = 10.0.2.50' 'netmask = 255.255.255.0' \
    'gateway = 10.0.2.1, 192.168.0.0, 255.255.0.0' 'gateway = 10.0.2.2' \
    'nameserver = 10.0.2.3' 'nameserver = 10.0.2.4' > "$guest/WATTCP.CFG"
run_guest netstatic
grep -q '^NETWORK STATIC OK$' "$dir/netstatic.result"
cp "$dir/dhcp.cfg" "$guest/WATTCP.CFG"
run_guest online
grep -q '^FTPS OK$' "$dir/online.result"
cmp "$guest/DOWN.BIN" "$server/Sub dir/probe #.bin"
cmp "$server/Sub dir/renamed.bin" "$server/Sub dir/probe #.bin"
test ! -e "$server/Sub dir/empty"
test ! -e "$server/Sub dir/remove.bin"
run_guest offline
grep -q '^OFFLINE OK$' "$dir/offline.result"
logins=$(grep -Fc "USER 'finder' logged in." "$dir/server.log" || true)
run_guest refused
grep -q '^TLS REFUSAL OK$' "$dir/refused.result"
test "$(grep -Fc "USER 'finder' logged in." "$dir/server.log" || true)" -eq "$logins"
openssl req -new -newkey rsa:2048 -x509 -sha256 -nodes -days 2 -subj /CN=Wrong-CA \
    -keyout "$dir/wrong.key" -out "$guest/CACERT.PEM" > "$dir/wrong.log" 2>&1
run_guest wrongca
grep -q '^WRONG CA OK$' "$dir/wrongca.result"
run_guest missingcert
grep -q '^MISSING CERT OK$' "$dir/missingcert.result"
grep -Fq 'ftp certificate check begin path=C:/MISSING.PEM' "$guest/FTPSCERT.LOG"
grep -Eq 'ftp certificate check path=C:/MISSING.PEM error=[1-9][0-9]* \(.+\) \([0-9]+ ms\)' "$guest/FTPSCERT.LOG"
cp "$dir/server.pem" "$guest/CUSTOM.PEM"
run_guest customcert
grep -q '^CUSTOM CERT OK$' "$dir/customcert.result"
grep -Fq 'ftp certificate check path=C:/CUSTOM.PEM error=0 (ok)' "$guest/FTPSCERT.LOG"
run_guest wronghost
grep -q '^WRONG HOST OK$' "$dir/wronghost.result"
rm "$guest/CACERT.PEM"
run_guest skipcert
grep -q '^SKIP CERT OK$' "$dir/skipcert.result"
run_guest skiprefused
grep -q '^TLS REFUSAL OK$' "$dir/skiprefused.result"
cp "$dir/server.pem" "$guest/CACERT.PEM"
rm "$guest/FINDRNG.BIN"
run_guest noentropy
grep -q '^NO TLS ENTROPY OK$' "$dir/noentropy.result"
grep -Eq 'ftp TLS detail profile=[0-9]+: mbedTLS: cannot initialize TLS random generator' "$guest/FTPSRAND.LOG"
rm "$guest/CACERT.PEM" "$guest/DOWN.BIN" "$server/Sub dir/renamed.bin"
mkdir "$server/Sub dir/empty"
touch "$server/Sub dir/remove.bin"
run_guest plain
grep -q '^PLAIN FTP OK$' "$dir/plain.result"
cmp "$guest/DOWN.BIN" "$server/Sub dir/probe #.bin"
cmp "$server/Sub dir/renamed.bin" "$server/Sub dir/probe #.bin"
test ! -e "$server/Sub dir/empty"
test ! -e "$server/Sub dir/remove.bin"
! grep -qi 'fixture' "$guest/CONNECT.INI"
printf 'DOS FTP and FTPS checks passed (%s)\n' "$dir"
