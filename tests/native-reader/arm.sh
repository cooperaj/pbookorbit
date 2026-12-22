#!/bin/sh
# Run from the repository root. Supply a separate, read-only firmware lab.
set -eu
: "${LAB:?Set LAB to the unpacked InkPad ARM lab}"
app=${1:-build/pbookorbit/B300-6.10/arm/pbookorbit.app}
test -f "$app"
test -d "$LAB/arm/ebrmain"
test -x "$LAB/tools/usr/bin/qemu-arm-static"
docker run --rm -i --platform linux/amd64 --network none --read-only --cap-drop ALL \
    --user 65534:65534 --tmpfs /tmp:rw,exec,size=40m --tmpfs /mnt:rw,exec,mode=1777,size=30m \
    --pids-limit 60 -v "$LAB:/fw:ro" -v "$PWD:/src:ro" \
    -v "$LAB/arm/ebrmain:/ebrmain:ro" -v "$(cd "$(dirname "$app")" && pwd)/$(basename "$app"):/input/pbookorbit.app:ro" \
    -v "${SDK_VOLUME:-pbookorbit-kit-b288}:/data:ro" -w /fw "${SDK_IMAGE:-pocketbook-sdk:bookworm}" sh -s <<'TEST'
set -eu
s=/data/sdks/B300-6.10/SDK-B300-6.10/usr
cc=$s/bin/arm-obreey-linux-gnueabi-gcc
inc=$s/arm-obreey-linux-gnueabi/sysroot/usr/local/include
$cc -I$inc -fPIC -shared /src/tests/native-reader/display.c -o /tmp/display.so
mkdir -p /mnt/ext1/system/config /mnt/ext1/system/bin /mnt/ext1/Books /mnt/secure /mnt/ext1/applications
cp /input/pbookorbit.app /tmp/pbo
chmod 755 /tmp/pbo

cat >/tmp/dialog.c <<'EOF'
#include <inkview.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
void InkViewMain(iv_handler h) { h(EVT_INIT,0,0); h(EVT_SHOW,0,0); }
void CloseApp() { _exit(0); }
void ClearScreen(void) {}
void FullUpdate(void) {}
void SetHardTimer(const char *n, iv_timerproc f, int ms) { if(ms==300 || atoi(getenv("BUTTON"))==0) f(); }
void Dialog3(int icon,const char *title,const char *text,const char *first,const char *second,const char *later,iv_dialoghandler cb) {
 fprintf(stderr,"%s %s [%s,%s,%s]\n",title,text,first,second,later);
 cb(atoi(getenv("BUTTON")));
}
EOF
$cc -I$inc -fPIC -shared /tmp/dialog.c -o /tmp/dialog.so
for i in 1 2 3 0; do
dir=$(mktemp -d /tmp/pbo-epub-XXXXXX)
echo '13.11 14.40' > "$dir/choosing"
timeout -k 1 8 tools/usr/bin/qemu-arm-static -E BUTTON=$i -E QT_ENABLE_REGEXP_JIT=0 -E LD_PRELOAD=/tmp/dialog.so:/tmp/display.so -L /fw/arm -E LD_LIBRARY_PATH=/lib:/ebrmain/lib /tmp/pbo --epub-choice "$dir" >/tmp/out 2>/tmp/errors
echo "$i -> $(cat "$dir/choice")"
test -e "$dir/visible"
expected=$i; if [ "$i" = 0 ]; then expected=3; fi
test "$(cat "$dir/choice")" = "$expected"
done
. /src/tests/native-reader/focus.sh
. /src/tests/native-reader/check.sh
. /src/tests/native-reader/service.sh
. /src/tests/native-reader/page.sh
TEST
