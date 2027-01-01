#!/bin/sh
# Local-only FTP, FTPS, and HTTPS tests with the Finder transport in a DOS guest.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
. "$ROOT/scripts/ne2000-driver.sh"
. "$ROOT/scripts/dos-test.sh"
dos_begin test-ftp-dos network staging 45 ftp
dir=$DIR
packet_driver=${FTP_PACKET_DRIVER:-$(ne2000_package "$ROOT/dosroot/C/driver" || true)}
if [ -z "$packet_driver" ]; then
    echo "run-ftp-test: put ne2000.zip or NE2000.COM in dosroot/C/driver" >&2
    exit 1
fi
python3 -c 'from pyftpdlib.handlers import TLS_FTPHandler' >/dev/null
guest=$dir/guest
server=$dir/server
mkdir -p "$guest" "$server/Sub dir/empty"
cp "$ROOT/bin/FTPTEST.EXE" "$guest"
mv "$DIR/CWSDPMI.EXE" "$guest"
mkdir -p "$guest/MODULES/PIC"
cp "$ROOT/bin/MODULES/NETWORK.DXE" "$ROOT/bin/MODULES/CURL.DXE" "$guest/MODULES/"
cp "$ROOT/bin/MODULES/PIC/STB.DXE" "$guest/MODULES/PIC/"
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
import struct
import sys
import time

subdir = Path(sys.argv[1])
# 1x1 red BMP with a 24-bit pixel and one padding byte.
bmp = struct.pack("<2sIHHI", b"BM", 58, 0, 0, 54)
bmp += struct.pack("<IiiHHIIiiII", 40, 1, 1, 1, 24, 0, 4, 0, 0, 0, 0)
(subdir.parent / "fixture.bmp").write_bytes(bmp + b"\x00\x00\xff\x00")

old_file = subdir / ("F" * 251 + ".bin")
old_file.write_bytes(b"Long remote filename\n")
old_time = time.mktime((2020, 2, 12, 12, 0, 0, 0, 0, -1))
os.utime(old_file, (old_time, old_time))
PY
touch "$server/Sub dir/remove.bin"
openssl req -new -newkey rsa:2048 -x509 -sha256 -nodes -days 2 \
    -subj /CN=10.0.2.2 -addext subjectAltName=IP:10.0.2.2 \
    -keyout "$dir/server.key" -out "$guest/CACERT.PEM" > "$dir/cert.log" 2>&1
cp "$guest/CACERT.PEM" "$dir/server.pem"
python3 "$ROOT/tests/ftp_fixture.py" "$dir" > "$dir/server.log" 2>&1 &
dos_server=$!
i=0
until [ -f "$dir/server.ready" ]; do
    if ! kill -0 "$dos_server" 2>/dev/null || [ "$i" -ge 50 ]; then
        cat "$dir/server.log" >&2
        exit 1
    fi
    i=$((i + 1))
    sleep .1
done
run_guest() {
    if [ "$1" != network ]; then
        dos_next "$1"
    fi
    mode=$1
    driver=
    entropy='SET FINDER_ENTROPY=HOST'
    if [ "$mode" != offline ]; then driver='NE2000 0x60 3 0x300 > DRIVER.TXT'; fi
    case $mode in plain|noentropy) entropy= ;; esac
    dos_config='[ethernet]
ne2000=on'
    dos_batch RUN "FTPTEST $mode > RESULT.TXT" RESULT.TXT
    dos_launch "$mode" "$driver" "$entropy" 'call RUN.BAT'
    dos_wait
    dos_check RUN RESULT.TXT "$2"
    # Preserve the shared fixture, but require fresh evidence for every mode.
    mv "$guest/RESULT.TXT" "$dir/$mode.result"
    mv "$guest/RUN.STA" "$dir/$mode.sta"
    mv "$guest/RUN.BAT" "$dir/$mode.bat"
}
run_guest network 'NETWORK DHCP OK'
test "$(grep -Fc 'Watt-32 startup: error 0 (ok)' "$guest/NETINFO.LOG")" -eq 1
test "$(grep -Fc 'Watt-32 network info: MAC available, IP set, gateway set, DNS servers' "$guest/NETINFO.LOG")" -eq 2
cp "$guest/WATTCP.CFG" "$dir/dhcp.cfg"
printf '%s\r\n' 'my_ip = 10.0.2.50' 'netmask = 255.255.255.0' \
    'gateway = 10.0.2.1, 192.168.0.0, 255.255.0.0' 'gateway = 10.0.2.2' \
    'nameserver = 10.0.2.3' 'nameserver = 10.0.2.4' > "$guest/WATTCP.CFG"
if grep -Fq 'CURL.DXE' "$guest/NETINFO.LOG"; then
    echo "Unexpected CURL.DXE load during network setup" >&2
    exit 1
fi
run_guest netstatic 'NETWORK STATIC OK'
cp "$dir/dhcp.cfg" "$guest/WATTCP.CFG"
run_guest modules 'NETWORK MODULES OK'
run_guest websocket "WEBSOCKET OK"
test "$(grep -Fc 'Watt-32 shutdown: error 0 (ok)' "$guest/NETDXE.LOG")" -eq 2
grep -Fq 'CURL.DXE: error 1 (missing)' "$guest/NETDXE.LOG"
grep -Fq 'NETWORK.DXE: error 1 (missing)' "$guest/NETDXE.LOG"
run_guest online 'FTPS OK'
cmp "$guest/DOWN.BIN" "$server/Sub dir/probe #.bin"
cmp "$server/Sub dir/renamed.bin" "$server/Sub dir/probe #.bin"
test ! -e "$server/Sub dir/empty"
test ! -e "$server/Sub dir/remove.bin"
run_guest offline 'OFFLINE OK'
logins=$(grep -Fc "USER 'finder' logged in." "$dir/server.log" || true)
run_guest refused 'TLS REFUSAL OK'
test "$(grep -Fc "USER 'finder' logged in." "$dir/server.log" || true)" -eq "$logins"
openssl req -new -newkey rsa:2048 -x509 -sha256 -nodes -days 2 -subj /CN=Wrong-CA \
    -keyout "$dir/wrong.key" -out "$guest/CACERT.PEM" > "$dir/wrong.log" 2>&1
run_guest wrongca 'WRONG CA OK'
run_guest missingcert 'MISSING CERT OK'
grep -Fq 'ftp certificate check begin path=C:/MISSING.PEM' "$guest/FTPSCERT.LOG"
grep -Eq 'ftp certificate check path=C:/MISSING.PEM error=[1-9][0-9]* \(.+\) \([0-9]+ ms\)' "$guest/FTPSCERT.LOG"
cp "$dir/server.pem" "$guest/CUSTOM.PEM"
run_guest customcert 'CUSTOM CERT OK'
grep -Fq 'ftp certificate check path=C:/CUSTOM.PEM error=0 (ok)' "$guest/FTPSCERT.LOG"
run_guest wronghost 'WRONG HOST OK'
rm "$guest/CACERT.PEM"
run_guest skipcert 'SKIP CERT OK'
run_guest skiprefused 'TLS REFUSAL OK'
cp "$dir/server.pem" "$guest/CACERT.PEM"
rm "$guest/FINDRNG.BIN"
run_guest noentropy 'NO TLS ENTROPY OK'
grep -Eq 'ftp TLS detail profile=[0-9]+: mbedTLS: cannot initialize TLS random generator' "$guest/FTPSRAND.LOG"
rm "$guest/CACERT.PEM" "$guest/DOWN.BIN" "$server/Sub dir/renamed.bin"
mkdir "$server/Sub dir/empty"
touch "$server/Sub dir/remove.bin"
run_guest plain 'PLAIN FTP OK'
grep -Fq 'FTP MANAGER OK' "$dir/plain.result"
cmp "$guest/DOWN.BIN" "$server/Sub dir/probe #.bin"
cmp "$server/Sub dir/renamed.bin" "$server/Sub dir/probe #.bin"
test ! -e "$server/Sub dir/empty"
test ! -e "$server/Sub dir/remove.bin"
test -r "$guest/CONNECT.INI"
if grep -qi 'fixture' "$guest/CONNECT.INI"; then
    echo "Unexpected fixture value in CONNECT.INI" >&2
    exit 1
fi
ln -s /dev/urandom "$guest/FINDRNG.BIN"
printf 'timezone=+02:00\r\n' > "$guest/FINDER.INI"
run_guest timezone 'TIMEZONE HTTPS OK'
printf 'DOS FTP, FTPS, and HTTPS checks passed (%s)\n' "$dir"
