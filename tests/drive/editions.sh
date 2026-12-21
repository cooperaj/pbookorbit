#!/bin/bash
# Screenshots of the app against the linked editions fixtures (tests/fixtures/editions),
# served by tests/drive's fake server. Run by make drive, in the kit's container; makes
# tests/drive/out/<screen>.png for each screen named, or for all of them.
#   make drive                          every screen
#   make drive DRIVE_ARGS="book-info"   one
set -eu

out=/test/out
mkdir -p "$out"

# The fake server, built beside the tests (make test uses the same build folder)
(cd /out/tests && "$PB_SDK_USR/local/qt6/bin/qmake" PLATFORM=linux /src/tests/tests.pro >/dev/null \
    && make -j"$(nproc)" sub-drive >/dev/null)

# The app's own folder. On the PC build inkview's paths are relative to the working folder,
# so the log, covers, downloads and the default database all live in ./system: this keeps
# the emulator's own away from the drive.
rm -rf "$out/pc"
mkdir -p "$out/pc/system/mnt/ext1" "$out/pc/system/cache"
cp -r /out/pc/system/language /out/pc/system/themes "$out/pc/system/"
mkdir "$out/pc/system/config"
find /out/pc/system/config -mindepth 1 -maxdepth 1 ! -name 'pbookorbit.*' -exec cp -r {} "$out/pc/system/config/" \;
ln -s /out/pc/system/fonts "$out/pc/system/fonts"

rm -f "$out/test.db"
/out/tests/drive/fakeserver 8765 editions/routes.json "$out/test.db" > "$out/requests.log" 2>&1 &
server=$!
for _ in $(seq 50); do grep -q Listening "$out/requests.log" && break; sleep 0.1; done

app=
start() {
    (cd "$out/pc" && PBOOKORBIT_DB="$out/test.db" exec /out/pc/pbookorbit.app) &
    app=$!
    sleep 10
}
# The emulator ignores SIGTERM
stop() {
    kill -9 "$app" 2>/dev/null || true
    wait "$app" 2>/dev/null || true
}
tap() {
    xdotool mousemove "$1" "$2" click 1
    sleep "${3:-3}"
}
hold() {
    xdotool mousemove "$1" "$2" mousedown 1
    sleep 1.5
    xdotool mouseup 1
    sleep 2
}
shot() {
    import -window root -crop 632x840+0+0 "$out/$1.png"
}

# The Books library
library() {
    start
    shot library
    stop
}

# The Audiobooks library, chosen from the library menu. The choice is saved, so it goes
# last.
audiobooks() {
    start
    tap 120 152
    tap 156 331
    shot audiobooks
    stop
}

# Series, with each series' count of works
series() {
    start
    tap 390 790 6
    shot series
    stop
}

# Authors, with each author's count of works
authors() {
    start
    tap 540 790 6
    shot authors
    stop
}

# Series, then Dune: a view of every library
series_books() {
    start
    tap 390 790
    tap 300 225
    shot series-books
    stop
}

# Dune's Book info, from the library's menu for it
book_info() {
    start
    hold 256 230
    tap 420 222 4
    shot book-info
    stop
}

# Dune's editions in the Books library, from its Book info's Edition field
editions() {
    start
    hold 256 230
    tap 420 222 4
    tap 500 410 4
    shot editions
    stop
}

# Dune's editions in every library, from a view of every library
editions_every_library() {
    start
    tap 390 790
    tap 300 225
    hold 256 230
    tap 420 222 4
    tap 500 330 4
    shot editions-every-library
    stop
}

# Dune's Book info from a view of every library, on the audiobook
book_info_audiobook() {
    start
    tap 390 790
    tap 300 225
    hold 256 230
    tap 420 222 4
    tap 345 451 4
    shot book-info-audiobook
    stop
}

# Dungeon Crawler Carl's Book info: an ebook and an audiobook, one edition each
book_info_carl() {
    start
    hold 256 320
    tap 420 313 4
    shot book-info-carl
    stop
}

# Project Hail Mary's Book info: one record with an ebook and an audiobook
book_info_hail_mary() {
    start
    hold 256 500
    tap 420 493 4
    shot book-info-hail-mary
    stop
}

# The download dialog for Dungeon Crawler Carl, whose audiobook is another edition
download_carl() {
    start
    tap 300 320 5
    shot download-carl
    stop
}

# The download dialog for Dune in a view of every library, with two audiobook editions
download_dune() {
    start
    tap 390 790
    tap 300 225
    tap 300 230 5
    shot download-dune
    stop
}

screens=("$@")
[ ${#screens[@]} -gt 0 ] || screens=(library series authors series-books book-info editions editions-every-library book-info-audiobook book-info-carl
                                        book-info-hail-mary download-carl download-dune audiobooks)
for screen in "${screens[@]}"; do
    "${screen//-/_}"
done

kill "$server"
