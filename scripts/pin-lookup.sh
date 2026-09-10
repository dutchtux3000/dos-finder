#!/bin/sh
# Print "URL SIZE MD5 SHA256" for NAME from scripts/pins.txt.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
NAME=$1
LINE=$(awk -v n="$NAME" '$1 == n { print; exit }' "$ROOT/scripts/pins.txt")
if [ -z "$LINE" ]; then
    echo "pin-lookup: unknown pin '$NAME'" >&2
    exit 1
fi
echo "$LINE" | awk '{ print $2, $3, $4, $5 }'
