# Source after the dialog tests in the isolated ARM lab.
set -eu
${cc%gcc}g++ -std=c++17 -Wl,--wrap=readlink -I$inc -I/src/src /src/tests/native-reader/service.cpp -o /tmp/service
timeout -k 1 10 tools/usr/bin/qemu-arm-static -L /fw/arm -E LD_LIBRARY_PATH=/lib:/ebrmain/lib /tmp/service
