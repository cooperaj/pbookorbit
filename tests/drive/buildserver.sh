#!/bin/bash
# Builds tests/drive's fake server beside the tests (make test uses the same build folder),
# for editions.sh and fakeserver.sh
set -eu

mkdir -p /out/tests
cd /out/tests
"$PB_SDK_USR/local/qt6/bin/qmake" PLATFORM=linux /src/tests/tests.pro >/dev/null
make -j"$(nproc)" sub-drive >/dev/null
