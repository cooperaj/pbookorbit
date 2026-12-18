# Developer overview

PBookOrbit browses a BookOrbit server, saves books and audiobooks on a PocketBook
and hands them to the device's reader or player. For installation and screenshots
see the [project README](../README.md). For firmware and SDK findings
see [NOTES.md](../NOTES.md).

## Decisions and open work

- The [roadmap](roadmap.md) lists current work, the ordered queue of ready
  tickets and the backlog.
- [Architecture decision records](adr/README.md) explain the choices behind
  device integration, rendering, local data and updates.
- [Tickets](tickets/README.md) group open work by component. Each ticket
  includes checks for completion and links to the relevant code or evidence.

## Technical guides

**The app**

- [ARCHITECTURE.md](ARCHITECTURE.md): the objects QML sees, book and group lists,
  libraries, filters, requests, and what keeps them in step
- [LIST_PAGES.md](LIST_PAGES.md): the shared list frame, queries, rows, search and the
  pages in `main.qml`
- [SIGNING_IN_AND_OFFLINE.md](SIGNING_IN_AND_OFFLINE.md): sessions, going offline and back,
  and lists built from downloaded books
- [LOCAL_DATA.md](LOCAL_DATA.md): the database, settings, cached lists, group details,
  covers and reading dates
- [DOWNLOADS.md](DOWNLOADS.md): downloads and finding books already on the device

**On the device**

- [LAUNCHER_TILE.md](LAUNCHER_TILE.md): the home screen tile and the task manager
- [UPDATES.md](UPDATES.md): checking for and installing updates, and the launcher script
- [EINK.md](EINK.md): keeping screen updates few and fast
- [ACCESSIBILITY.md](ACCESSIBILITY.md): the system's text size, bold, contrast and font
- [LANGUAGES.md](LANGUAGES.md): translations, and dates and numbers by language
- [DIAGNOSTICS.md](DIAGNOSTICS.md): the diagnostics log and the firmware's screen update log

**Tests and the server**

- [TESTS.md](TESTS.md): running, laying out and writing tests
- [TEST_HELPERS.md](TEST_HELPERS.md): the test app, fake server, `UiTestCase`,
  `AppTestCase` and fake inkview
- [BOOKORBIT_API.md](BOOKORBIT_API.md): the BookOrbit API calls the app makes

## First build

The [qmake project](../pbookorbit.pro) gets its PocketBook build rules from the
`kit/` submodule. The pinned kit documents a Linux host with Git and Podman or Docker.
The app also uses Make. The interactive emulator needs X11 or XWayland. Budget
roughly 4–6 GB per SDK. See `kit/README.md` after checkout.

From the repository root, run `git submodule update --init --recursive` to
check out the pinned kit.

### Build and test

Run setup in a separate Make invocation after the checkout. The [Makefile](../Makefile)
chooses the kit command as soon as Make reads the file. If `kit/pb.sh` is missing at
that point, even the setup recipe will try to run `pb` from `PATH`.

```sh
make setup       # build the container image and fetch the SDK
make test        # PC build and headless tests
make run         # interactive emulator
make run-offline # emulator with the network forced off
```

Make uses [sdks.conf](../sdks.conf) and defaults to `B288-6.12`, overriding any
selection saved by `pb use`. Set `PB_SDK` for both setup and subsequent builds.
For the [InkPad Color 3 (PB743K3)](https://github.com/katadelos/eink-emulator/blob/main/docs/pocketbook-743k3.md),
run `make setup PB_SDK=B300-6.10` then `make arm PB_SDK=B300-6.10`.
See [DEV-01](tickets/device.md#dev-01-verify-startup-and-update-rollback) for device checks.
For other B300 devices on firmware 6.12, use `B300-6.12` in both commands.
For firmware 6.10 or 6.11 on those devices, use `B300-6.10`.
For direct kit commands, export `PB_SDKS_CONF="$PWD/sdks.conf"` and `PB_SDK` first.

For an existing kit elsewhere, pass `PB_KIT=/path/to/pocketbook-kit` to Make.
Use `make test-map` without the SDK to list test names. It reads source files only.

## Where to start a change

Paths in the middle column are relative to `src/`. The last column names test
files under `tests/`.

| Behaviour | Start here | Example tests |
|---|---|---|
| Sign-in, token refresh, reconnect | `core/session.cpp`, `core/network.cpp`, `qml/LoginPage.qml` | `qml/app/tst_session.qml`, `qml/app/tst_offline.qml` |
| Navigation, sort and filters | `qml/main.qml`, `qml/ListQuery.qml`, `core/listfilter.cpp` | `qml/components/tst_listquery.qml`, `qml/app/tst_libraries.qml` |
| Library, search and books of a group | `core/booklists.cpp`, `core/pagedbooklist.cpp`, `qml/BookListPage.qml` | `qml/app/tst_paging.qml`, `qml/app/tst_search.qml` |
| Collections, series and authors | `core/grouplists.cpp`, `core/grouplist.cpp`, `core/groupdetails.cpp` | `qml/app/tst_collections.qml`, `qml/app/tst_authorseries.qml` |
| Pairing ebook and audio editions | `core/bookrecords.cpp` (`companionKey` uses normalised title and first author) | `unit/bookrecords/tst_bookrecords.cpp` |
| Finding, saving and opening files | `core/bookfinder.cpp`, `core/downloads.cpp`, `core/openbook.cpp` | `qml/app/tst_gettingbooks.qml`, `qml/app/tst_readingbooks.qml` |
| Covers, night mode and text sizing | `ui/covers.cpp`, `ui/eink.cpp`, `ui/accessibility.cpp` | `qml/components/tst_cover.qml`, `qml/components/tst_styledtext.qml` |
| Updates and restarts | `core/updater.cpp`, `core/launcherfiles.cpp`, `launcher.sh` | `unit/updates/tst_updates.cpp`, `qml/app/tst_updating.qml` |

## Following a book through the app

1. **Startup.** [main.cpp](../src/main.cpp) creates the long-lived objects and exposes
   them to QML. [main.qml](../src/qml/main.qml) supplies local books and prepares the
   library query. The first frame triggers `BookOrbitClient::start()`. With a saved
   session it reloads the library and theme. A fresh sign-in triggers the same method
   via `Session::started`. To observe cached rows while refresh is pending, see
   [tst_startupcache.qml](../tests/qml/app/tst_startupcache.qml).
2. **Browsing.** `ListPage` reports visible rows. `PagedBookList` fetches book pages
   on demand. `GroupList` loads group rows, sorts them locally and looks up their
   books for details. Both use `BookListModel`. The active page applies a shared
   filter change immediately. Hidden pages catch up when shown. Search takes its
   own copy of the filter each time it opens.
3. **Download.** [Downloads](../src/core/downloads.cpp) streams to a temporary
   `.part` file, renames it without overwriting existing files, saves the book and
   path in a SQLite transaction and requests a library scan. The `downloaded`
   signal triggers `Details::loadBook` to save details for offline use.
4. **Offline.** A cached list can show a title that has no file. For offline lists,
   `Downloads::downloadedBooks()` checks recorded paths on disk. QML passes those
   books to `BookOrbitClient::setLocalBooks()` at startup and when the download
   revision changes. A collection also needs membership data from an earlier online
   lookup. See [offline behaviour](SIGNING_IN_AND_OFFLINE.md) and [open issues](../TODO.md).

## Device builds and updates

`make arm` builds the executable. `make release` runs [release.sh](../scripts/release.sh)
to package it as `pbookorbit/pbookorbit` alongside the launcher `pbookorbit.app`.
Run `make setup PB_SDK=<sdk>` once for each release target. By default these are
`B288-6.12`, `B300-6.12`, `B288-6.10`, `B300-6.10` and `RK3566-6.11`.
The 6.10 builds keep updates available to B288 and B300 devices on firmware
6.10 and 6.11. The InkPad One uses a separate hard-float build.
The pinned GitHub SDK may require QML compilation at startup on the PB1030.
See [device checks](tickets/device.md#dev-06-run-the-armhf-build-on-inkpad-one).

The [updater](UPDATES.md) selects a release file for the device's chip
and firmware. The [launcher](../src/launcher.sh) swaps in
the staged binary and restores the previous one if the new process exits with an
error in under 30 seconds. Test that shell script on the device. The offscreen suite
uses simulated firmware calls and does not run the device launcher.
