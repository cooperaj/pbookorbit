# Source in the same isolated ARM lab as the wake choice tests.
set -eu
$cc -I$inc -fPIC -shared /src/tests/native-reader/check.c -o /tmp/check.so
for i in 1 2 0 4 6 7 11; do
    dir=$(mktemp -d /tmp/pbo-epub-XXXXXX)
    touch "$dir/checking"
    if [ "$i" = 11 ]; then touch "$dir/checked"; fi
    timeout -k 1 8 tools/usr/bin/qemu-arm-static -E BUTTON=$i -E CHECKED="$dir/checked" \
        -E QT_ENABLE_REGEXP_JIT=0 -E LD_PRELOAD=/tmp/check.so:/tmp/display.so \
        -L /fw/arm -E LD_LIBRARY_PATH=/lib:/ebrmain/lib /tmp/pbo --wake-choice "$dir" 42 0 \
        >/tmp/out 2>/tmp/errors || { tail /tmp/errors; exit 1; }
    echo "check $i -> $(ls "$dir" | tr '\n' ' ')"
    test "$(cat "$dir/choice")" = 3
    case "$i" in
        0) test -e "$dir/expired";;
        1) test -e "$dir/cancelled"; test -e "$dir/returned";;
        2) test -e "$dir/checked"; test -e "$dir/returned"; test ! -e "$dir/cancelled";;
        *) test ! -e "$dir/visible";;
    esac
done
# Exercise the firmware's Dialog and Dialog3 without a simulated tap.
$cc -I$inc -fPIC -shared /src/tests/native-reader/inkview.c -o /tmp/notice.so
dir=$(mktemp -d /tmp/pbo-epub-XXXXXX)
touch "$dir/checking"
timeout -k 1 15 tools/usr/bin/qemu-arm-static -E BUTTON=2 -E CHECKED="$dir/checked" \
    -E QT_ENABLE_REGEXP_JIT=0 -E LD_PRELOAD=/tmp/notice.so:/tmp/display.so \
    -L /fw/arm -E LD_LIBRARY_PATH=/lib:/ebrmain/lib /tmp/pbo --wake-choice "$dir" 42 0 \
    >/tmp/out 2>/tmp/errors || { tail /tmp/errors; exit 1; }
echo "InkView check -> $(ls "$dir" | tr '\n' ' ')"
for name in page-exact visible checked returned; do test -e "$dir/$name"; done
test ! -e "$dir/cancelled"
