#!/bin/bash
# The fake BookOrbit server for make run-fake, run by make fake-server in a container of its
# own. Other containers on its network reach it as fakeserver. Each start signs a new
# database in to it, /out/fake/test.db, and removes the books downloaded with the last one.
#   ROUTES=editions/routes.json   the responses, in tests/fixtures
set -eu

# Built beside the tests, as for make drive
(mkdir -p /out/tests && cd /out/tests && "$PB_SDK_USR/local/qt6/bin/qmake" PLATFORM=linux /src/tests/tests.pro >/dev/null \
    && make -j"$(nproc)" sub-drive >/dev/null)

mkdir -p /out/fake
rm -f /out/fake/test.db
rm -rf "/out/pc/system/mnt/ext1/Books" "/out/pc/system/mnt/ext1/Audio Books"

# The server is this container's first process, which ignores Ctrl-C unless it handles it,
# so the shell stays first and stops it
/out/tests/drive/fakeserver 8765 "${ROUTES:-editions/routes.json}" /out/fake/test.db fakeserver &
server=$!
trap 'kill "$server"' INT TERM
wait "$server"
