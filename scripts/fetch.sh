#!/bin/sh
# Download URL to DEST, verify size + MD5 + SHA-256. Skip if DEST already matches.
# Usage: fetch.sh DEST URL SIZE MD5 SHA256
set -eu

if [ "$#" -ne 5 ]; then
    echo "usage: $0 DEST URL SIZE MD5 SHA256" >&2
    exit 2
fi

DEST=$1
URL=$2
SIZE=$3
MD5=$4
SHA256=$5

verify() {
    path=$1
    got_size=$(wc -c < "$path" | tr -d ' ')
    if [ "$got_size" != "$SIZE" ]; then
        echo "fetch: size mismatch for $path: got $got_size want $SIZE" >&2
        return 1
    fi
    got_md5=$(md5sum "$path" | awk '{print $1}')
    if [ "$got_md5" != "$MD5" ]; then
        echo "fetch: MD5 mismatch for $path: got $got_md5 want $MD5" >&2
        return 1
    fi
    got_sha=$(sha256sum "$path" | awk '{print $1}')
    if [ "$got_sha" != "$SHA256" ]; then
        echo "fetch: SHA-256 mismatch for $path: got $got_sha want $SHA256" >&2
        return 1
    fi
    return 0
}

if [ -f "$DEST" ] && verify "$DEST"; then
    echo "fetch: $DEST already pinned, skip"
    exit 0
fi

mkdir -p "$(dirname "$DEST")"
TMP=$DEST.part
rm -f "$TMP"

download() {
    if command -v curl >/dev/null 2>&1; then
        curl -L --fail --retry 3 --retry-delay 2 -o "$TMP" "$URL"
    elif command -v wget >/dev/null 2>&1; then
        wget -O "$TMP" "$URL"
    else
        echo "fetch: need curl or wget" >&2
        return 1
    fi
}

if ! download; then
    echo "fetch: download failed: $URL" >&2
    rm -f "$TMP"
    exit 1
fi

if ! verify "$TMP"; then
    rm -f "$TMP"
    exit 1
fi

mv -f "$TMP" "$DEST"
echo "fetch: wrote $DEST"
