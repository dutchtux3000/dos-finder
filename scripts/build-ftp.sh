#!/bin/sh
# Build Finder's FTP and HTTP libcurl and Mbed TLS, with Watt-32 on DOS.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
target=$1
out=$root/build/ftp-$target
jobs=${FTP_BUILD_JOBS:-4}
dist=$root/third_party/dist

unpack() {
    name=$1 archive=$2 source=$3
    set -- $(awk -v name="$name" '$1 == name { print $2, $3, $4, $5 }' "$root/scripts/pins.txt")
    "$root/scripts/fetch.sh" "$dist/$archive" "$1" "$2" "$3" "$4"
    if [ ! -d "$source" ]; then
        mkdir -p "$out"
        stage=$(mktemp -d "$out/unpack.XXXXXX")
        tar xf "$dist/$archive" --strip-components=1 -C "$stage"
        if [ "$name" = curl ]; then
            patch -d "$stage" -p1 < "$root/patches/curl-8.23.0-watt32.patch"
        fi
        mv -T "$stage" "$source"
    fi
}

curl=$root/third_party/curl-8.23.0
mbed=$root/third_party/mbedtls
watt=$root/third_party/watt32
if [ "$target" = sources ]; then
    unpack curl curl-8.23.0.tar.xz "$curl"
    if [ ! -f "$curl/.finder-lazy-tls" ]; then
        patch -d "$curl" -p1 < "$root/patches/curl-8.23.0-watt32-lazy-tls.patch"
        touch "$curl/.finder-lazy-tls"
    fi
    unpack mbedtls mbedtls-3.6.7.tar.bz2 "$mbed"
    mkdir -p "$out"
    touch "$out/ready"
    exit 0
fi
set --
if [ "$target" = dos ]; then
    "$root/scripts/fetch-nasm.sh"
    export W32_NASM_="${W32_NASM_:-$root/tools/nasm/bin/nasm}"
    unpack watt32 watt32-9dab1c2.tar.gz "$watt"
    export PATH="$root/tools/djgpp/bin:$PATH"
    export DJGPP_PREFIX=i586-pc-msdosdjgpp
    if [ ! -e "$watt/src/djgpp.mak" ]; then
        (cd "$watt/src" && sh configur.sh djgpp)
    fi
    cp "$root/patches/watt32-djgpp/djgpp.err" "$watt/inc/sys/"
    cp "$root/patches/watt32-djgpp/syserr.c" "$watt/src/build/djgpp/"
    make -C "$watt/src" -f djgpp.mak -j"$jobs"

    port_header=$root/src/platform/ftp_tls_dos.h
    cmake -S "$mbed" -B "$out/mbed" -DCMAKE_SYSTEM_NAME=Generic \
        -DCMAKE_C_COMPILER="$DJGPP_PREFIX-gcc" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$out/tls" -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF \
        "-DMBEDTLS_USER_CONFIG_FILE=$port_header" "-DCMAKE_C_FLAGS=-U__STRICT_ANSI__"
    cmake --build "$out/mbed" -j"$jobs"
    cmake --install "$out/mbed"
    "$DJGPP_PREFIX-gcc" -std=gnu11 -I"$out/tls/include" \
        "-DMBEDTLS_USER_CONFIG_FILE=\"$port_header\"" \
        -c "$root/src/platform/ftp_tls_dos.c" -o "$out/ftp_tls_dos.o"
    "$DJGPP_PREFIX-ar" rcs "$out/tls/lib/libmbedcrypto.a" "$out/ftp_tls_dos.o"
    # DJGPP alarm() returns the newly requested delay. Curl treats it
    # as an old alarm and rearms it after DNS. Let Watt-32 bound DNS
    # without SIGALRM and preserve curl's other signal handling.
    set -- -DCMAKE_SYSTEM_NAME=DOS "-DCMAKE_C_COMPILER_TARGET=$DJGPP_PREFIX" \
        "-DCMAKE_C_COMPILER=$DJGPP_PREFIX-gcc" "-DWATT_ROOT=$watt" \
        "-DCMAKE_C_FLAGS=-DMBEDTLS_USER_CONFIG_FILE=\\\"$port_header\\\"" \
        -DHAVE_ALARM:BOOL=OFF \
        -DENABLE_IPV6=OFF -DCURL_DISABLE_SOCKETPAIR=ON -DENABLE_THREADED_RESOLVER=OFF
else
    cmake -S "$mbed" -B "$out/mbed" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$out/tls" -DCMAKE_INSTALL_LIBDIR=lib \
        -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF
    cmake --build "$out/mbed" -j"$jobs"
    cmake --install "$out/mbed"
fi
for proto in DICT FILE GOPHER IMAP LDAP LDAPS MQTT POP3 RTSP SMTP IPFS TELNET TFTP; do
    set -- "$@" "-DCURL_DISABLE_$proto=ON"
done
cmake -S "$curl" -B "$out/curl" -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=OFF -DBUILD_CURL_EXE=OFF -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_STATIC_LIBS=ON -DCURL_USE_OPENSSL=OFF -DCURL_USE_MBEDTLS=ON \
    -DCURL_USE_LIBPSL=OFF -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
    -DCURL_USE_LIBSSH2=OFF -DCURL_DISABLE_WEBSOCKETS=OFF -DCURL_DISABLE_PROXY=ON -DENABLE_UNIX_SOCKETS=OFF \
    "-DMBEDTLS_INCLUDE_DIR=$out/tls/include" "-DMBEDTLS_LIBRARY=$out/tls/lib/libmbedtls.a" \
    "-DMBEDX509_LIBRARY=$out/tls/lib/libmbedx509.a" \
    "-DMBEDCRYPTO_LIBRARY=$out/tls/lib/libmbedcrypto.a" "$@"
cmake --build "$out/curl" --target libcurl_static -j"$jobs"
touch "$out/ready"
