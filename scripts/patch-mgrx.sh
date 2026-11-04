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

# Ctrl+Shift+arrow has state ControlMask|ShiftMask, which matched no
# table, so the key was dropped. Fall through to the Control table.
# kbstat already carries GRKBS_SHIFT. DOS reports the Control key and
# the shift bit together, and does not need this change.
GREV=$ROOT/third_party/mgrx-1.5.1/src/input/grev_x11.c
if [ -f "$GREV" ]; then
    if grep -q 'ControlMask | ShiftMask' "$GREV"; then
        echo "patch-mgrx: Ctrl+Shift keys already mapped"
    else
        tmp=$GREV.tmp
        awk '
            /^[[:space:]]*case ControlMask:$/ && !done {
                print "        /* Ctrl+Shift uses the Control codes. kbstat still has SHIFT. */"
                print "        case ControlMask | ShiftMask:"
                done = 1
            }
            { print }
        ' "$GREV" > "$tmp"
        mv "$tmp" "$GREV"
        echo "patch-mgrx: map Ctrl+Shift keys through the Control table"
    fi
fi

# XLookupString turns Ctrl+2 into NUL and Ctrl+3 into ESC, and the
# control table has no XK_0..XK_4, so those chords never arrive as
# digits. Pass XK_0..XK_4 through as '0'..'4'. kbstat still has CTRL.
# Ctrl+[ is also ESC from lookup, and Ctrl+] is 0x1D. Pass the
# brackets from the keysym so a lookup that returns nothing still
# delivers them. kbstat still has CTRL, which separates Ctrl+[ from Escape.
if [ -f "$GREV" ]; then
    if grep -q 'keysym <= XK_4' "$GREV"; then
        echo "patch-mgrx: Ctrl+digit keys already mapped"
    elif grep -q 'keysym <= XK_3' "$GREV"; then
        sed -i 's/keysym <= XK_3/keysym <= XK_4/g' "$GREV"
        echo "patch-mgrx: map Ctrl+4 with the digit keys"
    else
        tmp=$GREV.tmp
        awk '
            /if \(\(count == 1\) && \(\(state & Mod1Mask\) == 0\)\) \{/ && !latin {
                print "    /* Ctrl+0..4: pass the digit. X lookup yields NUL and ESC for 2 and 3. */"
                print "    if ((state & ControlMask) != 0 && (state & Mod1Mask) == 0 &&"
                print "        keysym >= XK_0 && keysym <= XK_4) {"
                print "        *p1 = (long)(0x30 + (keysym - XK_0));"
                print "        *p2 = 1;"
                print "        return 1;"
                print "    }"
                latin = 1
            }
            /if \(\(\(status == XLookupChars\) \|\| \(status == XLookupBoth\)\)/ && !utf {
                print "    /* Ctrl+0..4: pass the digit. X lookup yields NUL and ESC for 2 and 3. */"
                print "    if ((state & ControlMask) != 0 && (state & Mod1Mask) == 0 &&"
                print "        keysym >= XK_0 && keysym <= XK_4) {"
                print "        *p1 = (long)(0x30 + (keysym - XK_0));"
                print "        *p2 = 1;"
                print "        return 1;"
                print "    }"
                utf = 1
            }
            { print }
        ' "$GREV" > "$tmp"
        mv "$tmp" "$GREV"
        echo "patch-mgrx: map Ctrl+0..4 to digit keys"
    fi
fi

if [ -f "$GREV" ]; then
    if grep -q 'keysym == XK_bracketleft' "$GREV"; then
        echo "patch-mgrx: Ctrl+bracket keys already mapped"
    else
        tmp=$GREV.tmp
        awk '
            { print }
            /keysym <= XK_4\) \{/ { digit = 1; next }
            digit && /return 1;/ {
                getline
                print
                print "    /* Ctrl+[ and Ctrl+]: lookup yields ESC and 0x1D, or nothing. */"
                print "    if ((state & ControlMask) != 0 && (state & Mod1Mask) == 0 &&"
                print "        keysym == XK_bracketleft) {"
                print "        *p1 = 0x1b;"
                print "        *p2 = 1;"
                print "        return 1;"
                print "    }"
                print "    if ((state & ControlMask) != 0 && (state & Mod1Mask) == 0 &&"
                print "        keysym == XK_bracketright) {"
                print "        *p1 = 0x1d;"
                print "        *p2 = 1;"
                print "        return 1;"
                print "    }"
                digit = 0
            }
        ' "$GREV" > "$tmp"
        mv "$tmp" "$GREV"
        echo "patch-mgrx: map Ctrl+[ and Ctrl+] from the keysym"
    fi
fi
