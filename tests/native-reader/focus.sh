#!/bin/sh
# Run in the isolated ARM lab with the SDK compiler and QEMU.
set -eu
$cc -I$inc -fPIC -shared /src/tests/native-reader/focus.c -o /tmp/focus.so
for i in 1 2 3 0 4 5 6 7 8 9; do
    dir=$(mktemp -d /tmp/pbo-epub-XXXXXX)
    echo '17.62 19.53' > "$dir/choosing"
    timeout -k 1 8 tools/usr/bin/qemu-arm-static -E BUTTON=$i -E QT_ENABLE_REGEXP_JIT=0 \
        -E LD_PRELOAD=/tmp/focus.so:/tmp/display.so -L /fw/arm -E LD_LIBRARY_PATH=/lib:/ebrmain/lib \
        /tmp/pbo --wake-choice "$dir" 42 0 >/tmp/out 2>/tmp/errors || { tail /tmp/errors; exit 1; }
    echo "$i -> $(cat "$dir/choice") $(ls "$dir" | tr '\n' ' ')"
    case "$i" in
        0) expected=3; test -e "$dir/expired";;
        1|2|3) expected=$i; test -e "$dir/visible";;
        4|5|6|7) expected=3; test ! -e "$dir/visible";;
        8|9) expected=2; test -e "$dir/visible";;
    esac
    test "$(cat "$dir/choice")" = "$expected"
    test ! -e "$dir/waiting" && test ! -e "$dir/closing" || exit 1
    if [ "$expected" = 2 ]; then test -e "$dir/returned"; fi
    case "$i" in
        4) test ! -e "$dir/page-active" && test ! -e "$dir/page-task";;
        9) test -e "$dir/page-task";;
        *) test -e "$dir/page-active";;
    esac
done
