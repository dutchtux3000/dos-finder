# Shared by the DOSBox launcher and the headless FTP test.
ne2000_package() {
    for candidate in "$1"/[Nn][Ee]2000.[Cc][Oo][Mm] \
                     "$1"/[Nn][Ee]2000/[Nn][Ee]2000.[Cc][Oo][Mm] \
                     "$1"/[Nn][Ee]2000.[Zz][Ii][Pp]; do
        if [ -f "$candidate" ]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    return 1
}

ne2000_stage() {
    case $1 in
        *.[Zz][Ii][Pp]) unzip -C -p "$1" NE2000.COM > "$2" || return 1 ;;
        *) cp "$1" "$2" || return 1 ;;
    esac
    [ -s "$2" ]
}
