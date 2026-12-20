# How PBookOrbit works

Notes for working on the app: how it's put together, how it talks to BookOrbit, what it
stores on the device and how it fits into the PocketBook system. Build instructions are in
the [README](../README.md#development), and firmware and SDK findings are in
[NOTES.md](../NOTES.md).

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

**Native EPUB sync**

- [Setup and behaviour](READER_SYNC.md)
- [ADR-014 Verify the EPUB and protect progress](adr/014-native-epub-progress.md)
- [ADR-015 Launch the native reader and verify wake jumps](adr/015-epub-launch-and-wake.md)
- [ADR-016 Queue reading time separately](adr/016-reading-sessions.md)

**On the device**

- [LAUNCHER_TILE.md](LAUNCHER_TILE.md): the home screen tile and the task manager
- [UPDATES.md](UPDATES.md): checking for and installing updates, and the launcher script
- [EINK.md](EINK.md): keeping screen updates few and fast
- [ACCESSIBILITY.md](ACCESSIBILITY.md): the system's text size, bold, contrast and font
- [LANGUAGES.md](LANGUAGES.md): translations, and dates and numbers by language
- [DIAGNOSTICS.md](DIAGNOSTICS.md): the diagnostics log and the firmware's screen update log

**Tests and the server**

- [Native reader findings](READER_FINDINGS.md) and [regression tests](TESTS.md#native-reader-sync)
- [TESTS.md](TESTS.md): running, laying out and writing tests
- [TEST_HELPERS.md](TEST_HELPERS.md): the test app, fake server, `UiTestCase`,
  `AppTestCase` and fake inkview
- [BOOKORBIT_API.md](BOOKORBIT_API.md): the BookOrbit API calls the app makes
