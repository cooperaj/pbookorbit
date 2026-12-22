#!/bin/sh
# Source inside the isolated ARM lab.
set -eu
$cc -I$inc -fPIC -shared -DPBO_TEST_REAL_CANVAS /src/tests/native-reader/focus.c -o /tmp/real.so
for i in 2 9; do
    dir=$(mktemp -d /tmp/pbo-epub-XXXXXX)
    echo '20.44 20.90' >"$dir/choosing"
    timeout -k 1 15 tools/usr/bin/qemu-arm-static -E BUTTON=$i -E QT_ENABLE_REGEXP_JIT=0 \
        -E LD_PRELOAD=/tmp/real.so:/tmp/display.so -L /fw/arm -E LD_LIBRARY_PATH=/lib:/ebrmain/lib \
        /tmp/pbo --wake-choice "$dir" 42 0 >/tmp/out 2>/tmp/errors || { tail /tmp/errors; exit 1; }
    grep 'PAGE' /tmp/errors
    test -e "$dir/page-exact"
done
