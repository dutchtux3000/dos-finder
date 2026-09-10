#!/bin/sh
# Fetch + patch + build MGRX for Linux X11. Does not fetch DJGPP.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
"$ROOT/scripts/fetch-mgrx.sh"
"$ROOT/scripts/patch-mgrx.sh"
"$ROOT/scripts/build-mgrx-x11.sh"
echo "bootstrap: MGRX X11 ready"
