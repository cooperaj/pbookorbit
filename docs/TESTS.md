# Tests

## Running them

`make test` builds the app and the tests for PC, then runs the tests headless in the
kit's build container, on Qt's offscreen platform. It prints Qt's PASS/FAIL line for each
test and exits non-zero if any failed.

`make test-map` prints what the tests cover, from their names: each file's tests as
sentences, under the first sentence of its opening comment. A test's name is the sentence
it's listed as, so `test_failedDownloadCanBeTriedAgain` reads "Failed download can be
tried again".

For a shorter run, choose a suite. A plain `make test` always runs everything.

| Command | Tests |
| --- | --- |
| `make test SUITE=fast` | C++ except the longer reader comparison tests |
| `make test SUITE=unit` | All C++ tests |
| `make test SUITE=readercompare` | Reader comparison only. Any folder name under `tests/unit/` works. |
| `make test SUITE=qml` | All QML tests |

The kit still builds the PC app and the shared test library.

## What's where

| Folder | Holds |
|---|---|
| `tests/unit/<name>/` | One C++ test program each, written with Qt Test (`tst_<name>.cpp`) |
| `tests/qml/app/` | Tests of the whole app, a file per thing a user does (`tst_gettingbooks.qml`) |
| `tests/qml/components/` | Tests of one component on its own |
| `tests/qml/helpers/` | `UiTestCase` and `AppTestCase`, which the QML tests build on |
| `tests/support/` | `FakeServer`, `FakeInkview` and `FakeKeyboard` |
| `tests/fixtures/` | The JSON and files the fake server replies with |
| `tests/fixtures/editions/` | Books with linked editions, written by its `make.py`, with `routes.json` for `fakeServer.respondFrom()` |
| `tests/drive/` | The fake server as a program, and the drive script for `make drive` |
| `tests/appcore/` | Shared code in `src/sources.pri` as a static library. Device startup and InkView dialogs are built separately. |

In a C++ test every private slot is a test, a `<test>_data()` slot makes it data-driven,
and `QSignalSpy` records signals. QML tests use Qt Quick Test: every `tst_*.qml` under
`tests/qml/` is picked up, and each `test_*` function in one runs as a test. They import
the QML straight from `src/qml`.

## Screenshots with a fake server

`make drive` takes screenshots of the app in the emulator against the books in
`tests/fixtures/editions`, with no BookOrbit server or sign-in. It runs
`tests/drive/editions.sh` in the kit's container, which builds `fakeserver`, signs a new
`test.db` in to it, and starts the app for each screen. `DRIVE_ARGS` names the screens, for
example `make drive DRIVE_ARGS=book-info`; all of them by default.

Everything goes in `tests/drive/out/`: the screenshots, `requests.log` with each request
the app sent, and the app's own folder. The emulator's log, cover cache and database are
not touched. After a change to `make.py`, run `python3 tests/fixtures/editions/make.py`.

## Running the app against a fake server

`make fake-server` runs the same `fakeserver` in a container of its own, on the
network `pbookorbit-fake` under the name `fakeserver`, until Ctrl-C. Each start signs a new
`/out/fake/test.db` in to it and removes the books downloaded with the last one. `make
run-fake`, in another terminal, opens the app on that network with that database, so it
works against the fixtures without a real server. Both build in `build/fake`, so that
emulator has its own settings, such as the screen size, and its own covers and downloads.
`ROUTES` picks the server's responses, `editions/routes.json` by default (see
`tests/drive/fakeserver.sh`). Requests without a response get 404.

## Adding a test

- **C++:** copy a folder under `tests/unit/`, rename its `.pro` and `.cpp`, and add it to
  `SUBDIRS` and the `depends` lines in `tests/tests.pro`.
- **QML:** add a `tst_<name>.qml` to a folder under `tests/qml/`, with an `AppTestCase` or
  `UiTestCase` (from `import "../helpers"`) whose `name` says what it covers.

## Writing tests

A test goes in the lowest layer where its subject is the whole story:

- `app/`: what a user can do, through the whole app. A file per goal, such as getting a
  book onto the device, not per page.
- `components/`: what a shared component promises that is awkward to reach through the
  app: layout, gestures, the edge cases of its inputs. Behaviour several views share is
  tested once, here or through one view, and each view's file keeps only its own wiring.
- `unit/`: logic on its own, as tables of inputs and results.

In `app/`, one test follows the main path from the user's first tap to the outcome, named
for what the user can do: `test_aUserCanDownloadABookAndReadIt`. A variant gets a test of
its own when its outcome differs, named for that outcome:
`test_aFailedDownloadCanBeTriedAgain`. A step on the way, such as a button showing or a
dialog opening, is part of the journey rather than a test. So is something not on offer,
checked where the user would look for it (no Delete in the menu of a book that isn't on
the device).

Tests act as the user does. They tap rows, and tap and wait for text by what the screen
says (`tapText("Delete")`, `expectText(...)`), keeping `objectName` for things without
text, such as icon buttons and lists. When choosing among options, they pick one that
isn't first, so the order alone can't pass.

They check what a user or the device would see: text on screen, a row's on-device mark,
files in `Books`, what the system was asked to open, and what is still there after
`reopen()`. They don't check the app's own records, such as `downloads.isOnDevice()` or a
page's properties. The exception is the requests sent to the server, where the point is
how few there are.

`make test-map` shows a file's tests as sentences; each should read as something the app
does.

## Native reader sync

Run `make test-map` and `make test`. The [sync tests](../tests/unit/readercompare/)
use temporary databases, a fake BookOrbit server, synthetic EPUBs and
controlled snapshots of the native reader. They cover account consent,
file matching, stale replies, foreground changes, conflict resolution,
delayed position saves, session retry and wake cancellation. QML tests
exercise the reading progress page, opt-in and EPUB startup.

Run `python3 -B tests/native-reader/handler.py` to test the installed shell
handler with a temporary configuration, simulated client and fake reader.

The optional [ARM checks](../tests/native-reader/arm.sh) run in an offline
Docker container with a private IPC namespace. Supply a separate local
folder containing the extracted firmware in `arm/` (including
`arm/ebrmain`) and a static executable at `tools/usr/bin/qemu-arm-static`.
The SDK volume must contain `sdks/B300-6.10/SDK-B300-6.10`. From the
repository root, use the matching kit image and the built ARM executable.

```sh
LAB=/path/to/lab SDK_VOLUME=pbookorbit-kit-b288 SDK_IMAGE=pocketbook-sdk:bookworm \
  sh tests/native-reader/arm.sh build/pbookorbit/B300-6.10/arm/pbookorbit.app
```

See [device findings](READER_FINDINGS.md) for the limits of simulated
tasks and the remaining physical checks. Keep firmware, logs, personal
EPUBs and credentials out of fixtures.
