# Shared by the DOS test scripts. Call dos_begin before staging fixtures.
dos_record() {
    python3 "$ROOT/scripts/dos-report.py" "$DOS_TEST_RUN" "$dos_target" "$dos_mode" \
        "$dos_profile" "$DIR" "$dos_start" "$1" "$dos_phase" "${2:-$(date +%s%N)}"
}

dos_exit() {
    dos_rc=$?
    trap - EXIT
    if [ -n "${dos_server:-}" ]; then
        kill "$dos_server" 2>/dev/null || true
        wait "$dos_server" 2>/dev/null || true
    fi
    if [ "$dos_rc" -ne 0 ]; then
        echo "$dos_target [$dos_mode] $dos_phase failed (see $DIR)" >&2
    fi
    dos_record "$dos_rc"
    exit "$dos_rc"
}

dos_begin() {
    dos_target=${DOS_TEST_TARGET:-$1}
    dos_mode=$2
    dos_profile=$3
    dos_limit=$4
    dos_start=$(date +%s%N)
    DOS_TEST_RUN=${DOS_TEST_RUN:-$dos_start}
    mkdir -p "$ROOT/build"
    DIR=$(mktemp -d "$ROOT/build/$5-test-XXXXXX")
    guest=$DIR
    dos_phase=setup
    dos_record running
    trap dos_exit EXIT
    case "$dos_profile" in
        dosbox-x) dos_app=com.dosbox_x.DOSBox-X ;;
        staging|staging-display) dos_app=io.github.dosbox-staging ;;
    esac
    if ! flatpak info "$dos_app" >/dev/null 2>&1; then
        echo "Missing Flatpak $dos_app" >&2
        exit 1
    fi
    if [ -f "$ROOT/bin/CWSDPMI.EXE" ]; then
        cp "$ROOT/bin/CWSDPMI.EXE" "$DIR/"
    fi
}

# Transition only after the previous mode's host assertions have passed.
dos_next() {
    dos_change=${2:-$(date +%s%N)}
    dos_record 0 "$dos_change"
    dos_mode=$1
    dos_start=$dos_change
    dos_phase=setup
    dos_record running
}

# Arguments are batch basename, guest command and expected output filename.
dos_batch() {
    if find "$guest" -maxdepth 1 \( -iname "$3" -o -iname "$1.STA" -o -iname "$1.BAT" \) |
        grep -q .; then
        echo "stale report or reserved runner file in $guest" >&2
        exit 1
    fi
    printf '%s\r\n' '@echo off' \
        "echo START>C:\\$1.STA" "$2" \
        'if errorlevel 1 goto failed' \
        "echo DONE>>C:\\$1.STA" 'goto end' ':failed' \
        "echo FAIL>>C:\\$1.STA" ':end' > "$guest/$1.BAT"
}

# Additional arguments are autoexec lines before and including the batch call.
dos_launch() {
    dos_phase=emulator
    dos_log="$DIR/$1.log"
    dos_conf="$DIR/$1.conf"
    shift
    {
        if [ "$dos_profile" = dosbox-x ]; then
            printf '%s\n' '[sdl]' fullscreen=false videodriver=dummy output=surface \
                '[cpu]' core=auto cycles=max
        else
            printf '%s\n' '[sdl]' fullscreen=false '[dosbox]' startup_verbosity=quiet
        fi
        printf '%s\n' "${dos_config:-}" '[autoexec]' "mount C \"$guest\"" \
            "${CD_MOUNT:-}" 'C:' "$@" exit
    } > "$dos_conf"
    case "$dos_profile" in
        dosbox-x)
            set -- --env=SDL_VIDEODRIVER=dummy --env=SDL_AUDIODRIVER=dummy \
                "$dos_app" -conf "$dos_conf" -fastlaunch -exit ;;
        staging)
            set -- --env=SDL_VIDEODRIVER=dummy --env=SDL_AUDIODRIVER=dummy --env=TZ=UTC \
                "$dos_app" --noprimaryconf --nolocalconf --conf "$dos_conf" ;;
        staging-display)
            set -- --socket=wayland --socket=x11 --socket=fallback-x11 --share=ipc \
                --device=dri "$dos_app" --noprimaryconf --nolocalconf --conf "$dos_conf" ;;
    esac
    timeout -k 5 "$dos_limit" flatpak run --filesystem="$DIR" "$@" > "$dos_log" 2>&1 &
    dos_pid=$!
}

dos_wait() {
    dos_status=0
    wait "$dos_pid" || dos_status=$?
    if [ "$dos_status" -ne 0 ]; then
        case "$dos_status" in
            124) echo "emulator timed out" >&2 ;;
            *) echo "emulator exited with status $dos_status" >&2 ;;
        esac
        tail -30 "$dos_log" >&2
        exit "$dos_status"
    fi
}

dos_check() {
    dos_phase=guest
    python3 "$ROOT/scripts/check-dos-result.py" "$guest" "$@"
    dos_phase=host
}
