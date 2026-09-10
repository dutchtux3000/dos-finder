#!/bin/sh
# Rewrite selected assignments in makedefs.grx from patches/mgrx-1.5.1-makedefs.env.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
MADEFS=$ROOT/third_party/mgrx-1.5.1/makedefs.grx
ENVF=$ROOT/patches/mgrx-1.5.1-makedefs.env

if [ ! -f "$MADEFS" ]; then
    echo "patch-mgrx: missing $MADEFS (run fetch-mgrx.sh first)" >&2
    exit 1
fi

# Apply KEY=VALUE lines; leave CCOPT and everything else untouched.
while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in
        ''|\#*) continue ;;
    esac
    key=${line%%=*}
    val=${line#*=}
    if grep -q "^${key}=" "$MADEFS"; then
        # portable in-place: write a temp
        tmp=$MADEFS.tmp
        awk -v k="$key" -v v="$val" '
            BEGIN { done = 0 }
            $0 ~ "^" k "=" {
                print k "=" v
                done = 1
                next
            }
            { print }
            END {
                if (!done) print k "=" v
            }
        ' "$MADEFS" > "$tmp"
        mv "$tmp" "$MADEFS"
    else
        echo "patch-mgrx: warning: $key not found in makedefs.grx" >&2
    fi
done < "$ENVF"

echo "patch-mgrx: applied $ENVF"
