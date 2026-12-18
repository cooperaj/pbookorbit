# To do

## Device checks

- [ ] [DEV-01] **Startup and updates.** Test the B288 and B300 builds on hardware.
  On firmware 6.11, launch the 6.10 build and check the launcher's
  `glibc.rtld.execstack=2` workaround for executable-stack libraries.
  On the InkPad Color 3 (PB743K3) running firmware 6.10, verify that
  `B300-6.10` starts, displays the library, exits cleanly and starts again.
  Test the 6.12 builds on other devices running 6.12.
  Verify that the [launcher](src/launcher.sh) applies an update and rolls back
  after an early startup failure.
- [ ] [DEV-02] **System library database.** Confirm `files.storageid` on a
  6.11 device. Both 6.10 and 6.11 are enabled in [systemlibrary.cpp](src/core/systemlibrary.cpp).
  Inspect both databases on 6.12 read-only before enabling that release.
- [ ] [DEV-03] **Library scans.** Download a book and leave it unopened. Confirm it
  appears in the system library without a reboot, then delete it in PBookOrbit
  and confirm it disappears while KOReader's `.sdr` folder stays intact.
  Look for `library scan finished` in the trace log (`EVT_SCANSTOPPED`).
  The earlier Era Color test also opened the book, which may have triggered indexing.
  See [scanner observations](NOTES.md#getting-downloaded-books-into-the-system-library).
- [ ] [DEV-04] **Home screen tile.** Check contrast in night mode and icon dimensions
  across models, including 106 × 64 on the PB629.
- [ ] [DEV-05] **QML startup.** Compare the runtime and build versions in the
  “Qt …, QML compiled for …” log line. The B288 and B300 SDKs use Qt 6.8.2
  for 6.10 and Qt 6.10.3 for 6.12. A mismatch prevents use of the compiled QML.
  Time the first book list on the device. If it is slow, profile `BookRow` and
  `GroupRow` before changing bindings. See [Compiled QML](NOTES.md#compiled-qml).

## InkPad One (PB1030)

- [ ] [DEV-06] Verify the armhf build on the PB1030 and test which of the
  launcher's three `/ebrmain` paths the device requires.
- [ ] [DEV-07] Compare the actual SDK and firmware Qt versions on the device.
- [ ] [DEV-08] Confirm that the packaged `RK3566-6.11` release launches,
  restarts and selects the right update. Only a contributor's earlier build
  has been confirmed on hardware.

## Library and navigation

- [ ] [LIB-01] **Offline collections.** Show downloaded books even in collections the
  user never scrolled to online. Currently only collections looked up online
  have membership data in `collection_books`. Test again after an offline restart.
- [ ] [LIB-02] **Search failures.** Pass `bookOrbit.search.error` to the results list in
  [SearchPage.qml](src/qml/SearchPage.qml). Add a failed request to
  [tst_search.qml](tests/qml/app/tst_search.qml) and distinguish “Something
  went wrong” from a successful search with no results.
- [ ] [LIB-03] **Errors above populated lists.** Keep rows readable when a refresh
  fails. Consider a header icon that opens the full server error instead of
  squeezing raw HTTP messages under the toolbar.
- [ ] [LIB-04] **Large text.** Try growing toolbars, menu rows and buttons with their
  labels. At 2×, check that titles and filters remain readable and enough
  rows fit on each page.
- [ ] [LIB-05] **Jump rail.** Support dragging between sections and jumping by day or
  month for date sorts using the server's jump buckets.
- [ ] [LIB-15] **Other alphabets.** Show non-Latin jump buckets and prioritise
  the system language when space is limited.
- [ ] [LIB-06] **Sort labels.** Choose consistent wording for “Date added” in the library
  (`addedAt`) and “Recently added” in Series and Authors (`lastAddedAt`).
- [ ] [LIB-07] **Book actions.** Review which system actions to expose in the book
  menu and info page, including Mark as read, Add to collection, Favourites,
  and Select. Preserve existing Open with behaviour.
- [ ] [LIB-08] **Multiple formats.** Verify the Book info format switch in both directions
  when one edition is already downloaded. Check both files offline.

## Finding and updating local books

- [ ] [LIB-09] **Review uncertain matches.** [FindBooksDialog.qml](src/qml/FindBooksDialog.qml)
  counts `bookFinder.unsure` as unmatched. Show each file beside its suggested
  book and allow individual or bulk acceptance and rejection.
- [ ] [LIB-10] **Switching servers.** Offer Find books after signing in to a different
  server. Scope `findBooksOffered` by server and test that signing back in to
  the same server does not repeat the offer.
- [ ] [LIB-11] **File metadata.** Check which title, author, series and identifier
  fields the firmware exposes before parsing EPUB OPF or MOBI EXTH. Use them
  for offline details and for files whose names and hashes no longer match.
- [ ] [LIB-12] **Changed downloads.** Check whether `books/files` supplies a reliable
  hash, size or modification time. If the server copy changed, offer to
  replace it before opening and warn that reading positions and highlights
  may move. Keep the existing file until its replacement finishes downloading.
  KOReader's partial MD5 mismatch can limit progress sync to percentages and
  prevent bookmark and highlight sync (`positionCompatible` is false).

## Emulator and test coverage

- [ ] [DEV-09] **Exit crash.** Capture a backtrace for intermittent exit 139 after
  `hw_close` using gdb or a core dump. Try Home while offline and returning
  from an author's books. Headless runs have exited cleanly.
- [ ] [DEV-10] **Accidental exit.** Check whether a second Back tap lands on Home
  after a page closes. Evaluate a short delay before accepting Home taps.
- [ ] [LIB-13] **Reading status.** Add sample progress and statuses to emulator data
  so “Completed” and “N% read” can be checked in a full list. Formatting
  already has [unit coverage](tests/unit/bookrecords/tst_bookrecords.cpp).
- [ ] [LIB-14] **Author details.** Open the info page before the author's formats and
  series arrive. Verify that both appear when `bookOrbit.authors` updates,
  without reopening the page.

## BookOrbit compatibility

- [ ] [API-01] **Older servers.** Decide when to check `GET /app-info` for `version`
  and `features`, fall back to current behaviour or require a minimum version.
  See [the API notes](docs/BOOKORBIT_API.md).
- [ ] [API-02] **Linked editions (3.7).** When `book-links` is available, use `linked`
  and `linkedBooks` to group editions and `workCount` to count works. Keep
  `companionKey()` as a possible fallback for servers without links.
- [ ] [API-03] **Hidden libraries (3.9).** Ensure a series shared by visible and
  hidden libraries only lists books from visible libraries. Compare the
  all-libraries `/series` response with the results of `/books/query`.
- [ ] [API-04] **Series units (3.11).** Distinguish volumes, chapters and issues with
  `seriesUnit` and `seriesVolumeIndex`. Match online ordering in
  `PagedBookList::sortKey()` offline, including specials at the end.
- [ ] [API-05] **Cover versions.** Check server support for `coverVersionByBookId`
  on series and `coverVersion` on authors. Use these fields when available
  and keep the book lookup for formats.

[DEV-01]: docs/tickets/device.md#dev-01-verify-startup-and-update-rollback
[DEV-02]: docs/tickets/device.md#dev-02-check-the-library-databases-on-firmware-611-and-612
[DEV-03]: docs/tickets/device.md#dev-03-verify-indexing-after-downloads-and-deletions
[DEV-04]: docs/tickets/device.md#dev-04-check-the-home-screen-tile-in-day-and-night-modes
[DEV-05]: docs/tickets/device.md#dev-05-measure-qml-startup-and-first-list-rendering
[DEV-06]: docs/tickets/device.md#dev-06-run-the-armhf-build-on-inkpad-one
[DEV-07]: docs/tickets/device.md#dev-07-compare-inkpad-one-qt-versions
[DEV-08]: docs/tickets/device.md#dev-08-verify-the-packaged-inkpad-one-build
[LIB-01]: docs/tickets/library.md#lib-01-show-unopened-collections-offline
[LIB-02]: docs/tickets/library.md#lib-02-distinguish-search-failure-from-zero-results
[LIB-03]: docs/tickets/library.md#lib-03-keep-cached-rows-readable-after-a-failed-refresh
[LIB-04]: docs/tickets/library.md#lib-04-keep-controls-usable-at-twice-the-text-size
[LIB-05]: docs/tickets/library.md#lib-05-drag-the-jump-rail-and-navigate-date-sections
[LIB-06]: docs/tickets/library.md#lib-06-align-the-names-of-newest-first-sorts
[LIB-07]: docs/tickets/library.md#lib-07-decide-which-book-actions-to-expose
[LIB-08]: docs/tickets/library.md#lib-08-verify-access-to-the-other-format-after-downloading
[LIB-09]: docs/tickets/library.md#lib-09-review-uncertain-matches-before-linking-files
[LIB-10]: docs/tickets/library.md#lib-10-offer-find-books-separately-for-each-server
[LIB-11]: docs/tickets/library.md#lib-11-recover-metadata-from-local-files
[LIB-12]: docs/tickets/library.md#lib-12-offer-a-safe-replacement-when-a-server-file-changes
[DEV-09]: docs/tickets/device.md#dev-09-diagnose-the-intermittent-emulator-exit-crash
[DEV-10]: docs/tickets/device.md#dev-10-prevent-accidental-home-taps-after-navigating-back
[LIB-13]: docs/tickets/library.md#lib-13-exercise-reading-status-in-a-full-emulator-list
[LIB-14]: docs/tickets/library.md#lib-14-refresh-an-open-author-page-when-details-arrive
[API-01]: docs/tickets/bookorbit.md#api-01-decide-how-to-handle-older-servers
[API-02]: docs/tickets/bookorbit.md#api-02-group-linked-editions-and-count-works
[API-03]: docs/tickets/bookorbit.md#api-03-honour-libraries-hidden-from-series
[API-04]: docs/tickets/bookorbit.md#api-04-preserve-series-units-and-order-offline
[API-05]: docs/tickets/bookorbit.md#api-05-use-cover-versions-supplied-with-groups
[LIB-15]: docs/tickets/library.md#lib-15-navigate-non-latin-jump-buckets
