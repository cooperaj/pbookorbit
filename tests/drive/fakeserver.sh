#!/bin/bash
# The fake BookOrbit server for make run-fake, run by make fake-server in a container of its
# own. Other containers on its network reach it as fakeserver. Each start signs a new
# database in to it, /out/fake/test.db, and removes the books downloaded with the last one.
#   ROUTES=editions/routes.json   the responses, in tests/fixtures
set -eu

# Make runs this as the container's first process, which ignores Ctrl-C unless it has a
# trap. Bash runs a trap once the command it's waiting for ends, so Ctrl-C during the build
# stops it after the build.
trap 'exit 130' INT TERM
bash /src/tests/drive/buildserver.sh

mkdir -p /out/fake
rm -f /out/fake/test.db
rm -rf "/out/pc/system/mnt/ext1/Books" "/out/pc/system/mnt/ext1/Audio Books"

# The server runs in the background, so the trap can stop it at once
/out/tests/drive/fakeserver 8765 "${ROUTES:-editions/routes.json}" /out/fake/test.db fakeserver &
server=$!
trap 'kill "$server"' INT TERM
wait "$server"
