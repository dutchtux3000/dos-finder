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

# VESA calls both packed 24-bpp and padded 32-bpp modes 24 bpp.
# Keep the BIOS storage bpp so GrSetMode can select each one. MGRX
# derives the color count for 32-bpp modes from the RGB masks.
VESA=$ROOT/third_party/mgrx-1.5.1/src/vdrivers/vesa.c
python3 - "$VESA" <<'PY'
import sys

path = sys.argv[1]
with open(path) as source:
    text = source.read()
old = "\t\t   mp->bpp = 24;"
new = "\t\t   /* Finder: keep the BIOS bits per pixel. */"
if text.count(new) == 1:
    sys.exit(0)
if text.count(old) != 1:
    sys.exit("patch-mgrx: VESA 32-bpp mode did not match")
with open(path, "w") as source:
    source.write(text.replace(old, new, 1))
PY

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

# Preserve modified Tab before X lookup's byte path aliases Ctrl+Tab
# to Ctrl+I. Both legacy and UTF-8 lookup use the same keysym check.
if [ -f "$GREV" ]; then
    python3 - "$GREV" <<'PY'
import sys
path = sys.argv[1]
text = open(path).read()
marker = '/* finder-window-tab: keep Ctrl+Tab distinct from Ctrl+I. */'
if marker not in text:
    guard = '''    /* finder-window-tab: keep Ctrl+Tab distinct from Ctrl+I. */
    if ((keysym == XK_Tab || keysym == XK_ISO_Left_Tab) &&
        (state & (ControlMask | Mod1Mask)) != 0) {
        *p1 = (state & ControlMask) ? GrKey_Control_Tab : GrKey_Alt_Tab;
        *p2 = 1;
        return 1;
    }
'''
    anchors = ['    if ((count == 1) && ((state & Mod1Mask) == 0)) {',
               '    if (((status == XLookupChars) || (status == XLookupBoth))']
    for anchor in anchors:
        if text.count(anchor) != 1:
            sys.exit('patch-mgrx: modified Tab lookup anchor did not match')
        text = text.replace(anchor, guard + anchor, 1)
    open(path, 'w').write(text)
PY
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

# Shift+Delete is state ShiftMask. The shift table had no Delete, so
# X11 dropped the chord. Map it to GrKey_Delete. kbstat still has SHIFT.
# DOS already reports that key with GRKBS_SHIFT and does not need this.
KEYS=$ROOT/third_party/mgrx-1.5.1/src/input/x11keys.h
if [ -f "$KEYS" ]; then
    python3 - "$KEYS" <<'PY'
import sys
path = sys.argv[1]
text = open(path).read()
start = text.find("static KeyEntry _KTShift[]")
end = text.find("static KeyEntry _KTVoid[]")
if start < 0 or end < 0 or end < start:
    sys.exit("patch-mgrx: Shift key table was not found")
if "XK_Delete" in text[start:end]:
    sys.stderr.write("patch-mgrx: Shift+Delete already mapped\n")
else:
    rows = (
        "  { GrKey_Delete               , XK_Delete },\n"
        "  { GrKey_Delete               , XK_KP_Delete },\n"
    )
    close = text.rfind("};", start, end)
    if close < 0:
        sys.exit("patch-mgrx: Shift key table did not close")
    text = text[:close] + rows + text[close:]
    open(path, "w").write(text)
    sys.stderr.write("patch-mgrx: map Shift+Delete through the Shift table\n")
PY
fi

# CuteMouse WheelAPI: INT 33h AX=0011h returns AX=574Dh when BH on AX=3
# is a signed notch count. One press per notch. No horizontal source.
DJ2=$ROOT/third_party/mgrx-1.5.1/src/input/grev_dj2.c
if [ ! -f "$DJ2" ]; then
    echo "patch-mgrx: missing $DJ2" >&2
    exit 1
fi
if grep -q 'finder-wheel-api' "$DJ2"; then
    echo "patch-mgrx: DOS wheel already reported"
else
    python3 - "$DJ2" <<'PY'
import sys
path = sys.argv[1]
text = open(path).read()
old_vars = "static int mou_buttons;\nstatic int kbsysencoding = -1;\n"
new_vars = old_vars + (
    "\n/* finder-wheel-api: CuteMouse puts a signed notch count in BH. */\n"
    "static int wheel_probed = 0;\n"
    "static int wheel_api = 0;\n"
    "static int wheel_notches = 0;\n"
)
old_read = """static void _ReadMouseData(int *mb, int *mx, int *my)
{
    Int86Regs r;

    sttzero(&r);
    IREG_AX(r) = 11;                /* read mickey counters */
    int33(&r);
    *mx = (short)IREG_CX(r);
    *my = (short)IREG_DX(r);
    IREG_AX(r) = 3;                 /* read button state */
    int33(&r);
    *mb = IREG_BX(r);
}
"""
new_read = """static void _ReadMouseData(int *mb, int *mx, int *my)
{
    Int86Regs r;
    int bh;

    sttzero(&r);
    IREG_AX(r) = 11;                /* read mickey counters */
    int33(&r);
    *mx = (short)IREG_CX(r);
    *my = (short)IREG_DX(r);
    /* finder-wheel-api: probe once, before the first button read. */
    if (!wheel_probed) {
        wheel_probed = 1;
        sttzero(&r);
        IREG_AX(r) = 0x0011;
        int33(&r);
        wheel_api = (IREG_AX(r) == 0x574D);
    }
    sttzero(&r);
    IREG_AX(r) = 3;                 /* read button state */
    int33(&r);
    if (wheel_api) {
        /* BH is signed. DJGPP char is unsigned, so the test is explicit. */
        bh = (IREG_BX(r) >> 8) & 0xFF;
        if (bh & 0x80) bh -= 256;
        wheel_notches = bh;
        *mb = IREG_BX(r) & 0xFF;    /* buttons are BL; BH is not a button */
    } else {
        wheel_notches = 0;
        *mb = IREG_BX(r);
    }
}
"""
old_kb = "    if (kbhit()) {\n"
new_kb = """    if (wheel_notches != 0) {
        int steps, i, code;

        steps = wheel_notches;
        wheel_notches = 0;
        if (steps > 15) steps = 15;
        if (steps < -15) steps = -15;
        code = GRMOUSE_B5_PRESSED;
        if (steps < 0) {
            code = GRMOUSE_B4_PRESSED;
            steps = -steps;
        }
        evaux.type = GREV_MOUSE;
        evaux.kbstat = _GetKbstat();
        evaux.p1 = code;
        evaux.p2 = MOUINFO->xpos;
        evaux.p3 = MOUINFO->ypos;
        for (i = 0; i < steps; i++) {
            GrEventEnqueue(&evaux);
            nev++;
        }
    }

    if (kbhit()) {
"""
if old_vars not in text or old_read not in text or old_kb not in text:
    sys.stderr.write("patch-mgrx: grev_dj2.c did not match the wheel patch\\n")
    sys.exit(1)
text = text.replace(old_vars, new_vars, 1)
text = text.replace(old_read, new_read, 1)
text = text.replace(old_kb, new_kb, 1)
open(path, "w").write(text)
PY
    echo "patch-mgrx: report CuteMouse wheel notches"
fi

# GrEventRead polls this driver even when a playback deadline has passed.
# MGRX delay(1) waits inside INT 15h/AH=86h. A missed timer interrupt can
# then block the entire event loop. Keep the idle throttle, but bound it
# independently of the clock and return control to the caller.
python3 - "$DJ2" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
text = path.read_text()
old = "    if (nev == 0) delay(1); /* yield */"
new = """    if (nev == 0) {
        /* finder-idle-poll: avoid a blocking BIOS timer wait. */
        uclock_t start = uclock();
        int attempts;

        for (attempts = 0; attempts < 4096; attempts++) {
            __dpmi_yield();
            if (uclock() - start >= UCLOCKS_PER_SEC / 1000) break;
        }
    }"""
# Support an existing tree with the previous bounded-yield patch, too.
entry = "int _GrReadInputs(void)"
poll = """static int finder_poll;

void GrFinderPoll(GrEvent *event)
{
    finder_poll = 1;
    GrEventRead(event);
    finder_poll = 0;
}

""" + entry
guarded = new.replace("if (nev == 0)", "if (nev == 0 && !finder_poll)")
if text.count(guarded) == 1 and text.count(poll) == 1:
    sys.exit(0)
if text.count(old) == 1 and text.count("#include <dpmi.h>") == 1:
    text = text.replace("#include <dpmi.h>", "#include <dpmi.h>\n#include <time.h>", 1)
    text = text.replace(old, new, 1)
if text.count(new) != 1 or text.count(entry) != 1:
    sys.exit("patch-mgrx: DOS idle input poll did not match")
path.write_text(text.replace(entry, poll, 1).replace(new, guarded, 1))
PY
