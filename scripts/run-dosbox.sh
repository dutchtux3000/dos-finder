#!/bin/sh
# Stage the launcher, UI, installer, CWSDPMI, and Help into dosroot/C and run DOSBox.
# Linux dosroot/C is DOS C:\. Do not mount bin/ as C: or dosroot/ as D:.
#
# A package under dosroot/C/driver prefers Staging. DOSBOX overrides this.
# Default engine search order:
#   1. $DOSBOX if set (single binary name or path)
#   2. dosbox, dosbox-staging, dosbox-x on PATH
#   3. Flatpak io.github.dosbox-staging
#   4. Flatpak com.dosbox_x.DOSBox-X
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
EXE=$ROOT/bin/FINDER.EXE
UI_EXE=$ROOT/bin/FINDUI.EXE
INST=$ROOT/bin/INSTALL.EXE
CWS=$ROOT/bin/CWSDPMI.EXE
HELP_ZIP=$ROOT/bin/HELP.ZIP
MODULES=$ROOT/bin/MODULES
APPS=$ROOT/bin/APPS
HELLO_APP=$ROOT/build/dos/dev-apps/HELLO.APP
CROOT=$ROOT/dosroot/C
DROOT=$ROOT/dosroot/D
CONF=$ROOT/build/dosbox-run/finder.conf
. "$ROOT/scripts/ne2000-driver.sh"
PACKET_DRIVER=$(ne2000_package "$CROOT/driver" || true)

if [ ! -f "$EXE" ]; then
    echo "run-dosbox: missing $EXE (make dos)" >&2
    exit 1
fi
if [ ! -f "$INST" ]; then
    echo "run-dosbox: missing $INST (make dos)" >&2
    exit 1
fi
if [ ! -f "$UI_EXE" ]; then
    echo "run-dosbox: missing $UI_EXE (make dos)" >&2
    exit 1
fi
if [ ! -f "$CWS" ]; then
    echo "run-dosbox: missing $CWS (make bootstrap-djgpp)" >&2
    exit 1
fi

if [ ! -f "$HELP_ZIP" ]; then
    echo "run-dosbox: missing $HELP_ZIP (make dos)" >&2
    exit 1
fi
for decoder_dir in SND PIC VID; do
    if [ ! -d "$MODULES/$decoder_dir" ]; then
        echo "run-dosbox: missing $MODULES/$decoder_dir (make dos)" >&2
        exit 1
    fi
done

for network_module in NETWORK.DXE CURL.DXE; do
    if [ ! -f "$MODULES/$network_module" ]; then
        echo "run-dosbox: missing $MODULES/$network_module (make dos)" >&2
        exit 1
    fi
done

for app_dir in CALC.APP MIXER.APP PICTURE.APP EDITOR.APP VIEWER.APP SOUND.APP VIDEO.APP CDPLAYER.APP KYUSHIKI.APP; do
    for app_file in MANIFEST.INI MAIN.APP; do
        if [ ! -f "$APPS/$app_dir/$app_file" ]; then
            echo "run-dosbox: missing $APPS/$app_dir/$app_file (make dos)" >&2
            exit 1
        fi
    done
done

KIND=
CMD=

pick_flatpak() {
    app=$1
    if command -v flatpak >/dev/null 2>&1 \
        && flatpak info "$app" >/dev/null 2>&1; then
        return 0
    fi
    return 1
}

if [ -n "${DOSBOX:-}" ]; then
    CMD=$DOSBOX
    base=$(basename "$CMD")
    case $base in
        *staging*) KIND=staging ;;
        *dosbox-x*|*dosbox_x*) KIND=x ;;
        *) KIND=vanilla ;;
    esac
else
    if [ -n "$PACKET_DRIVER" ] && command -v dosbox-staging >/dev/null 2>&1; then
        CMD=dosbox-staging
        KIND=staging
    elif [ -n "$PACKET_DRIVER" ] && pick_flatpak io.github.dosbox-staging; then
        CMD=flatpak-staging
        KIND=staging
    elif command -v dosbox >/dev/null 2>&1; then
        CMD=dosbox
        KIND=vanilla
    elif command -v dosbox-staging >/dev/null 2>&1; then
        CMD=dosbox-staging
        KIND=staging
    elif command -v dosbox-x >/dev/null 2>&1; then
        CMD=dosbox-x
        KIND=x
    elif pick_flatpak io.github.dosbox-staging; then
        CMD=flatpak-staging
        KIND=staging
    elif pick_flatpak com.dosbox_x.DOSBox-X; then
        CMD=flatpak-x
        KIND=x
    else
        echo "run-dosbox: no DOSBox found (PATH or Flatpak DOSBox Staging / DOSBox-X)" >&2
        exit 1
    fi
fi

echo "run-dosbox: engine=$KIND cmd=$CMD"

mkdir -p "$CROOT" "$(dirname "$CONF")"
cp "$EXE" "$CROOT/FINDER.EXE"
cp "$UI_EXE" "$CROOT/FINDUI.EXE"
cp "$INST" "$CROOT/INSTALL.EXE"
cp "$CWS" "$CROOT/CWSDPMI.EXE"
cp "$HELP_ZIP" "$CROOT/HELP.ZIP"
rm -rf "$CROOT/MODULES"
cp -a "$MODULES" "$CROOT/MODULES"
mkdir -p "$CROOT/APPS"
for app_dir in CALC.APP MIXER.APP PICTURE.APP EDITOR.APP VIEWER.APP SOUND.APP VIDEO.APP CDPLAYER.APP KYUSHIKI.APP; do
    cp -a "$APPS/$app_dir" "$CROOT/APPS/"
done
if [ -f "$HELLO_APP/MANIFEST.INI" ] && [ -f "$HELLO_APP/MAIN.APP" ]; then
    cp -a "$HELLO_APP" "$CROOT/APPS/"
fi

DMOUNT=""
if [ -d "$DROOT" ]; then
    DMOUNT="mount D $DROOT"
fi

ETHERNET=
NETWORK_START=
if [ -n "$PACKET_DRIVER" ] && [ "$KIND" != staging ]; then
    echo "run-dosbox: NE2000 package needs DOSBox Staging; starting offline" >&2
    PACKET_DRIVER=
elif [ -n "$PACKET_DRIVER" ]; then
    DRIVER_DIR=$(dirname "$CONF")/network
    mkdir -p "$DRIVER_DIR"
    if ! ne2000_stage "$PACKET_DRIVER" "$DRIVER_DIR/NE2000.COM"; then
        echo "run-dosbox: cannot read NE2000.COM from $PACKET_DRIVER; starting offline" >&2
        PACKET_DRIVER=
    fi
fi
if [ -n "$PACKET_DRIVER" ]; then
    RNG=$CROOT/FINDRNG.BIN
    if [ -e "$RNG" ] || [ -L "$RNG" ]; then
        if [ "$(readlink "$RNG" || true)" != /dev/urandom ]; then
            echo "run-dosbox: $RNG is already in use" >&2
            exit 1
        fi
    else
        ln -s /dev/urandom "$RNG"
    fi
    if [ ! -e "$CROOT/WATTCP.CFG" ]; then
        printf 'my_ip = dhcp\r\n' > "$CROOT/WATTCP.CFG"
    fi
    ETHERNET='[ethernet]
ne2000=on
nicbase=300
nicirq=3'
    NETWORK_START="mount N $DRIVER_DIR -ro
N:\NE2000.COM 0x60 3 0x300
mount -u N
SET FINDER_ENTROPY=HOST"
fi

# Extra args (e.g. --800x600 / --1024x768) go to FINDER.EXE.
FINDER_CMD="FINDER.EXE"
if [ "$#" -gt 0 ]; then
    FINDER_CMD="FINDER.EXE $*"
fi

# Shared conf. Staging still accepts cycles=max and reads the mouse model.
# Other engines ignore builtin_dos_mouse_driver_model.
cat > "$CONF" <<EOF
[sdl]
fullscreen=false
[cpu]
core=auto
cycles=max
[dos]
xms=true
ems=true
umb=true
[dosbox]
machine=svga_s3
memsize=64
[mouse]
# DOSBox Staging built-in driver. wheel reports CuteMouse WheelAPI
# notches. Other engines ignore this key.
builtin_dos_mouse_driver_model=wheel
[midi]
mpu401=none
$ETHERNET
[autoexec]
mount C $CROOT
$DMOUNT
C:
$NETWORK_START
$FINDER_CMD
EOF

# Flatpak needs host files so the mount path is visible inside the sandbox.
# Also request X11 + Wayland so SDL can present (and SDL_VIDEODRIVER=x11 works).
FP_FS="--filesystem=host --socket=wayland --socket=x11 --socket=fallback-x11 --share=ipc --device=dri"
# Forward optional SDL_VIDEODRIVER (e.g. x11) into the sandbox.
FP_ENV=
if [ -n "${SDL_VIDEODRIVER:-}" ]; then
    FP_ENV="--env=SDL_VIDEODRIVER=$SDL_VIDEODRIVER"
fi

case $CMD in
    flatpak-staging)
        # shellcheck disable=SC2086
        exec flatpak run $FP_FS $FP_ENV io.github.dosbox-staging \
            --noprimaryconf --nolocalconf --conf "$CONF"
        ;;
    flatpak-x)
        # shellcheck disable=SC2086
        exec flatpak run $FP_FS $FP_ENV com.dosbox_x.DOSBox-X \
            -nopromptfolder -nomenu -fastlaunch -nogui -conf "$CONF"
        ;;
    *)
        case $KIND in
            staging)
                exec "$CMD" --noprimaryconf --nolocalconf --conf "$CONF"
                ;;
            x)
                exec "$CMD" -nopromptfolder -nomenu -fastlaunch -nogui -conf "$CONF"
                ;;
            *)
                exec "$CMD" -conf "$CONF"
                ;;
        esac
        ;;
esac
