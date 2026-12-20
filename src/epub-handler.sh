#!/bin/sh
# /mnt/ext1/system/bin/pbo-epub.app. Keep the firmware's book task and argv.
reader=/ebrmain/bin/eink-reader.app
client=/mnt/ext1/applications/pbookorbit/pbookorbit
config=/mnt/ext1/system/config/extensions.cfg
log=/mnt/ext1/pbo-epub-start.log

dialog=
mark() {
    if [ ! -L "$log" ]; then
        echo "V44 $(date '+%Y-%m-%d %H:%M:%S') ${dialog:+$dialog }$1" >"$log" || :
    fi
}

client_env() {
    export LC_ALL=en_US.UTF-8
    export QT_ENABLE_REGEXP_JIT=0
    export GLIBC_TUNABLES="${GLIBC_TUNABLES}${GLIBC_TUNABLES:+:}glibc.rtld.execstack=2"
}

# Firmware BusyBox 1.22.1 uses -t. Keep InkView in the foreground until
# it has closed, even if the owner has already published a result.
choose() {
    mark dialog-start
    (
        client_env
        exec /bin/busybox timeout -t 18 -s KILL "$client" --epub-choice "$reply"
    ) </dev/null >/dev/null 2>&1
    rc=$?
    dialog=dialog-ended
    [ -f "$reply/visible" ] || dialog=dialog-unseen
    case "$rc" in
        137|142) dialog=dialog-timeout; return 1 ;;
    esac
    [ -f "$reply/choice" ] && [ ! -L "$reply/choice" ] && [ -s "$reply/choice" ] || return 1
    mark waiting-result
    return 0
}

# One five-second window before the decision and a fresh one afterwards.
wait_result() {
    for second in 1 2 3 4 5; do
        for tick in 1 2 3 4 5 6 7 8 9 10; do
            [ ! -e "$reply/result" ] || return 0
            if [ -z "$dialog" ] && [ -f "$reply/choosing" ] && [ ! -L "$reply/choosing" ]; then
                return 0
            fi
            sleep 0.1 || return 1
        done
    done
    return 0
}

# Only one LF-terminated numeric text CFI. Edition and node validation
# belong to the client. Never interpret reply bytes as shell arguments.
read_result() {
    result=$reply/result
    [ -f "$result" ] && [ ! -L "$result" ] || return 1
    size=$(wc -c <"$result") || return 1
    [ "$size" -gt 0 ] && [ "$size" -le 540 ] || return 1
    IFS= read -r answer <"$result" || return 1
    [ "$size" -eq "$(printf '%s\n' "$answer" | wc -c)" ] || return 1
    [ "$answer" != local ] || return 0
    even='([2468]|[1-9][0-9]*[02468])'
    odd='([13579]|[1-9][0-9]*[13579])'
    printf '%s\n' "$answer" |
        grep -Eq "^pbr:/webkit[?]##epubcfi[(]/6/$even!/4(/$even)*/$odd(:(0|[1-9][0-9]*))?[)]$"
}

cleanup() {
    rm -f "$reply/result" "$reply/choosing" "$reply/choice" "$reply/visible"
    rmdir "$reply" 2>/dev/null || :
}

[ -x "$reader" ] || { mark reader-missing; exit 127; }
case "${1-}" in
    /*.[eE][pP][uU][bB]) ;;
    *) mark unexpected-arguments; exit 2 ;;
esac
for arg in "$@"; do
    case "$arg" in
        -force_read_position|-force_read_position=*|pbr:/webkit*|epubcfi*)
            mark explicit-position
            exec "$reader" "$@" -blink ;;
    esac
done

# A saved per-book choice may still invoke this handler after switch-off.
if [ ! -f "$config" ] || ! grep -iq '^epub:[^:]*:[^:]*:pbo-epub\.app[,:]' "$config"; then
    mark startup-off
elif [ ! -f "$1" ] || [ ! -x "$client" ]; then
    mark client-or-book-missing
elif reply=$(umask 077 && mktemp -d /tmp/pbo-epub-XXXXXX) && [ -d "$reply" ] && [ ! -L "$reply" ]; then
    trap 'cleanup; exit 1' HUP INT TERM
    mark background-requested
    (
        trap '' HUP
        client_env
        exec "$client" --epub-background "$1" "$reply"
    ) </dev/null >/dev/null 2>&1 &
    # An existing client can take over after this child has already exited.
    wait_result
    if [ ! -e "$reply/result" ] && [ -f "$reply/choosing" ] && [ ! -L "$reply/choosing" ]; then
        if ! choose 2>/dev/null; then
            mark no-choice
            cleanup
            trap - HUP INT TERM
            exec "$reader" "$@" -blink
        fi
        wait_result
    fi
    if read_result; then
        if [ "$answer" = local ]; then
            mark local
        elif (set -C; : >"$reply/accepted"); then
            # The client owns the mailbox after the acknowledgement.
            trap - HUP INT TERM
            mark position
            book=$1
            shift
            exec "$reader" "$book" -force_read_position "$answer" "$@" -blink
        else
            mark ack-failed
        fi
    elif [ -e "$reply/result" ]; then
        mark invalid-reply
    else
        mark no-reply
    fi
    cleanup
    trap - HUP INT TERM
else
    mark mailbox-unavailable
fi

# OpenBook would resolve the EPUB association back to this handler.
exec "$reader" "$@" -blink
