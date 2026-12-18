# Device and emulator tickets

For hardware checks, record the model, full firmware version, SDK and app revision
with each result. Keep personal data and device databases out of reports.

## DEV-01 Verify startup and update rollback

The [launcher](../../src/launcher.sh) sets `glibc.rtld.execstack=2` for libraries
that need an executable stack. It also installs staged updates. The
[update tests](../../tests/qml/app/tst_updating.qml) stop short of running the
device shell script.

- [ ] Launch the B288 and B300 6.10 packages on matching devices running 6.11.
  Check the launcher log for library loading errors and confirm the library opens.
- [ ] Launch `B300-6.10` on the InkPad Color 3 (PB743K3) running firmware 6.10.
  Confirm the library displays books, exit cleanly and relaunch.
- [ ] Repeat the startup check with both 6.12 packages on other matching
  devices running firmware 6.12.
- [ ] Stage a working update on a test device. Verify the new version starts and
  survives a clean exit and relaunch.
- [ ] Stage a test binary that exits with a nonzero status in under 30 seconds.
  Confirm the launcher restores and runs the previous version automatically.
  Save the relevant lines from `pbookorbit-launcher.log` before the next launch.

## DEV-02 Check the library databases on firmware 6.11 and 6.12

[System library access](../../src/core/systemlibrary.cpp) permits 6.10 and 6.11.
Confirm `files.storageid` on a 6.11 device as the existing evidence is indirect. The [schema notes](../../NOTES.md#the-systems-library-database) cover the
reader and audiobook player separately.

- [ ] For each firmware, inspect `explorer-3.db` and `audiobooks.db` read-only.
  Record schema versions and differences in the tables and columns queried.
- [ ] Run the existing queries read-only. Compare paths and timestamps against
  a known locally opened ebook and a played audiobook. Check that cloud copies
  and other profiles do not appear in the ebook results.
- [ ] Add 6.12 to `CHECKED_FIRMWARE` only after both checks pass for it.
  Cover version selection and the unsupported-version fallback with tests.

## DEV-03 Verify indexing after downloads and deletions

The [Era Color observation](../../NOTES.md#getting-downloaded-books-into-the-system-library)
involved opening the downloaded book. That may have indexed it independently of
the [scan request](../../src/core/downloads.cpp).

- [ ] Download a new test book and leave it unopened. Confirm it appears in the
  system library without a reboot.
- [ ] Delete the download in PBookOrbit. Verify that the book leaves the system
  library and a test KOReader `.sdr` directory and its contents remain intact.
- [ ] Record elapsed time for both changes. For each request, check the trace
  for `library scan finished` (`EVT_SCANSTOPPED`) and record any missing reply.

## DEV-04 Check the home screen tile in day and night modes

The [tile installer](../../src/ui/launchertile.cpp) uses the bundled
[icons](../../src/icons/). The [tile notes](../../NOTES.md#the-home-screen-tile)
report 110 × 110 on the Era Color and 106 × 64 on the PB629.

- [ ] Install the tile and restart each device. Check both the normal and focused
  icon against neighbouring tiles in day and night modes.
- [ ] Record the dimensions that keep the icon visible, the label aligned and
  the artwork legible on each model, including the PB629.
- [ ] If artwork changes, regenerate it with `make icons`. Verify that the tile
  still launches PBookOrbit after a restart.

## DEV-05 Measure QML startup and first list rendering

[Diagnostics](../../src/core/diagnostics.cpp) logs the runtime and build Qt
versions. A mismatch forces [QML compilation at startup](../../NOTES.md#compiled-qml).

- [ ] Capture the “Qt …, QML compiled for …” line for B288 and B300. Compare
  the runtime with Qt 6.8.2 for SDK 6.10 and Qt 6.10.3 for SDK 6.12.
- [ ] Time launch to the first readable list on repeated runs with the same
  library. Report cached and live results separately.
- [ ] If list rendering is slow, profile [BookRow](../../src/qml/BookRow.qml)
  and [GroupRow](../../src/qml/GroupRow.qml) before changing bindings. Repeat
  the timings after any change.

## DEV-06 Run the armhf build on InkPad One

The [app](../../src/main.cpp) selects software rendering and the
[launcher](../../src/launcher.sh) sets firmware paths on hard-float devices.
See [the contributor's observations](../../NOTES.md#rockchip-rk3566-inkpad-one--pb1030).

- [ ] Build `RK3566-6.11` and verify the binary requests `/lib/ld-linux-armhf.so.3`.
- [ ] Verify rendering, page turns and return from book details on the PB1030.
- [ ] Test each of the launcher's three added paths separately to establish
  whether `/ebrmain/lib`, `/ebrmain/plugins` and `/ebrmain/plugins/platforms`
  are all required. Verify B288 and B300 still start after any launcher change.

## DEV-07 Compare InkPad One Qt versions

The [SDK list](../../sdks.conf) pins the GitHub RK3566-6.11 archive.
[Device notes](../../NOTES.md#rockchip-rk3566-inkpad-one--pb1030) report
Qt 6.8.2 for that archive and Qt 6.10.3 for both the June SDK and firmware.
A mismatch causes [QML compilation at startup](../../NOTES.md#compiled-qml).

- [ ] Record the 6.11 SDK's build Qt and the PB1030 runtime Qt from the
  [startup log](../../src/core/diagnostics.cpp). Note whether they match.
- [ ] Compare with the June SDK on firmware 6.11 and record startup timings.
- [ ] Document each tested pairing and mark unverified firmware separately.

## DEV-08 Verify the packaged InkPad One build

The [release targets](../../Makefile) include `RK3566-6.11`. A contributor ran
an earlier build on the PB1030. Test the packaged update using the settings
from [DEV-06](#dev-06-run-the-armhf-build-on-inkpad-one) and the Qt versions
from [DEV-07](#dev-07-compare-inkpad-one-qt-versions).

- [ ] Run `make release` with all target SDKs installed and confirm the B288,
  B300 and RK3566 packages are produced.
- [ ] Inspect the [release archive](../../scripts/release.sh) for the launcher,
  executable and any required configuration. Install it unmodified on a PB1030.
- [ ] Launch from Applications and verify rendering, clean exit and relaunch.
  Check that the [updater](../../src/core/updater.cpp) selects a compatible
  RK3566 package for the device firmware.

## DEV-09 Diagnose the intermittent emulator exit crash

Interactive sessions have sometimes exited with status 139 just after
`hw_close`. Headless runs have exited cleanly. Follow the Home action from
[main.qml](../../src/qml/main.qml) through [application shutdown](../../src/main.cpp).

- [ ] Exercise Home while offline and immediately after returning from an
  author's books. Compare with closing the emulator window and headless runs.
  Record the steps, SDK, exit status and last log lines for each case.
- [ ] Run under gdb in the kit shell or collect a core dump locally. Capture
  a sanitised backtrace for the failing thread and identify the shutdown path.
- [ ] Repeat the failing sequence after the fix and record run counts and exit
  statuses. Keep the issue open if the crash cannot be reproduced.

## DEV-10 Prevent accidental Home taps after navigating back

Back and Home occupy the same position as pages close. A second tap can reach
[Home](../../src/qml/main.qml) and request a clean exit. Distinguish this from
[the exit crash](#dev-09-diagnose-the-intermittent-emulator-exit-crash).

- [ ] Return from an author's books and tap the same position twice quickly.
  Record whether the second tap emits `homeClicked`.
- [ ] Evaluate a short delay after returning to the main page. Verify a rapid
  repeat tap stays in the app and a deliberate Home tap still works.
- [ ] Extend the [header tests](../../tests/qml/app/tst_header.qml) to cover
  both cases and ordinary Home use on initial launch. Observe the signal
  without terminating the test runner.
