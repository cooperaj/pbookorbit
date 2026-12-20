# To do

- Larger text sizes: toolbars, the sub-toolbar, menu rows and buttons keep their height and
  cut their labels short, as the system apps do, so at 2x the library filter reads
  "ADAM'S …" and the title "POCKETBOOK × B…". Try letting them grow with their text
  instead, and see whether the lists stay usable with fewer rows to a page.
- Offline collections only know the books of collections looked up while online (see
  `group_details` in docs/LOCAL_DATA.md), so a collection never scrolled to online won't
  list its downloaded books offline.
- Jump rail: dragging along it, and jumping by date for the date sorts (the jump-buckets
  endpoint returns days or months for those).
- Jump rail: letters outside A–Z. BookOrbit's jump buckets fold accented Latin letters into
  A–Z but keep other scripts' first letters (Cyrillic, Greek; each CJK character is its own
  bucket), with no per-language alphabet (`letterJumpBucketExpr` in its
  `server/src/modules/book/jump-bucket-expr.ts`). The rail drops these: `letterEntries()`
  in `JumpRail.qml` only maps # and A–Z, and `letterSection()` puts anything else under #.
  Add an alphabet when the library has titles in it, first when the system language uses
  it, and compress the less relevant one with dots as series numbers do. CJK needs reading
  data BookOrbit doesn't have.
- Test data for reading status: the `app` test account has no reading progress or
  statuses, so "Completed" and "N% read" can't be seen in the emulator. Add a mock, e.g. an
  environment variable that makes `PagedBookList::decorateBook()` give books sample progress and statuses.
- Confirm the system library's schema on a 6.11 device: `files.storageid` is the one column
  the app reads that no 6.11 source shows (see NOTES.md, The system's library database).
- Find books: review unsure matches in a list. Since any title match is now offered, a
  device with many books can have dozens, and the dialog lists four and adds them all or
  none. Give them a page of their own, a row per file with the book it looks like, to
  accept or reject each (and all at once).
- Find books: offer it again after signing in to a different server. The offer is only
  made once per device (the `findBooksOffered` flag), so a second server's library is
  never offered, though "Find books on this device" in the menu still works.
- Read each book file's own metadata (title, authors, series, identifiers; EPUB's OPF,
  MOBI's EXTH), so Find books can match files whose name and hash no longer match the
  server's copy, and offline pages can show details nothing saved. Check first what the
  firmware offers for this rather than unzipping by hand.
- Quitting with the home button in the emulator sometimes crashes (segfault, exit 139,
  right after the emulator prints `hw_close`; the log stops without its usual shutdown
  lines). Seen a few times on 28 October 2026, at least once offline. Headless runs that
  quit with the home button or close the window exit cleanly, so it hasn't been
  reproduced. Next time, get a backtrace (run under gdb in `kit/pb.sh shell .`, or enable
  core dumps in the container). Seen again on 20 November 2026 going back from an author's
  books (`hw_close`, then the emulator closed). Home on the main header is where the back
  button is on the pages over it, so a quick extra back tap can quit the app without
  meaning to: consider ignoring Home for a second after a page closes.
- Check on the device that downloaded books show in the system library without a reboot
  (the app asks the scanner to scan; see NOTES.md for what else could be done).
- Reconnect in the menu sometimes does nothing. Seen once on the Era Color (21 December
  2026): Wi-Fi was back on, but the offline mark stayed and no rows came. A second try
  reconnected on the tap that opened the menu, before Reconnect could be tapped. Next time,
  copy `pbookorbit.log` before restarting the app, which replaces it. While a connection
  attempt is waiting for the server (up to 30 seconds), Reconnect joins it and shows nothing.
- Book menu: the system's menu also has Mark as read and Select.
- Favourites: find a view or filter for them, so their collection needn't be in the
  Collections view.
- Deleting a book asks the scanner to scan again: check on the device that the book also
  leaves the system library. KOReader's `.sdr` folder beside the book is left in place.
- Home screen tile: check it in night mode (the icons are black on white). Other devices
  will want other icon sizes (106x64 on a PB629).
- Check the log's "Qt ..., QML compiled for ..." line on the device: if the firmware's Qt
  isn't 6.8.2 the compiled QML is ignored and compiled on every launch (see NOTES.md,
  Compiled QML).
- Compiled QML: most bindings run as bytecode, not C++ (NOTES.md has why). Time how long
  the first book list takes to fill on the device; if it's slow, start with `BookRow` and
  `GroupRow` (typed functions, required properties, then typed units and singletons).
- Firmware 6.11 on B288/B300 devices (Era, Verse Pro, InkPad 4 and others since October
  2026): check the app starts. B288 devices take the B288-6.11 build; B300 ones run the
  6.10 build, as releases have no B300-6.11 file yet. The launcher sets `GLIBC_TUNABLES=...glibc.rtld.execstack=2`, KOReader's workaround for
  "firmware 6.11.1480 rejecting executable-stack system libraries" (koreader/koreader#15720),
  as the 6.10 SDK's `libinkview` and `libhwconfig` are marked executable-stack.
- InkPad One (PB1030, RK3566, firmware 6.11): confirm the RK3566-6.11 release runs on one
  (only a contributor's own build has so far), and whether the launcher needs all three
  `/ebrmain` paths (see Rockchip RK3566 in NOTES.md).
- Verta (RK3566, firmware 6.12, issue 5): confirm the RK3566-6.12 release runs on one. Ask
  for `pbookorbit-launcher.log` if it doesn't. The system library is read on 6.12 without
  its schema being checked there: confirm the Recently read sort has dates, or look for
  "system library: unexpected schema" in `pbookorbit.log`.
- Search: test what a failed search shows. If it hides the error (it likely says "No books
  found"), make it say "Something went wrong" like the other lists.
- Server errors: revisit the messages and how they show. The line above a list (library,
  books-of, the tabs) is messy and incomplete: raw text such as "Internal server error
  (HTTP 500)" squeezed between the sub-toolbar and the rows. Consider an icon in the
  header's title instead, like the offline one, that opens the details.
- Sort names: the Series and Authors tabs call their newest-first sort "Recently added"
  (`lastAddedAt`, when their latest book was added), while the library calls its own
  "Date added" (`addedAt`). They're much the same thing, so pick one name for both.
- Test the author info page picking up an author's formats and series when they arrive
  after the list (its `Connections` on `bookOrbit.authors`). Nothing covers it: splitting
  that `Connections` in the client refactor only showed up as a QML warning.
- Opening a downloaded book: if BookOrbit's file has changed since it was downloaded,
  offer the new copy first ("A newer copy is in BookOrbit. Download it? Your place and
  highlights may move."), and otherwise open the book as now. KOReader's BookOrbit plugin
  matches a book by its file's partial MD5; a copy whose bytes differ from the library
  file (`positionCompatible` false in its match) only syncs progress as a percentage, and
  its highlights and bookmarks don't sync until it's downloaded again. Found on the Era
  Color in November 2026: Mort, Equal Rites and Babylon's Ashes, copied on in September,
  no longer match their library files, while a book downloaded by PBookOrbit (Sourcery)
  matches exactly. Check what the API gives to compare against (a file hash, size or
  modified time on `books/files`), and keep the replace safe: download beside the old file
  and swap only when complete.
- Older BookOrbit servers: decide how the app copes with one that lacks newer API parts
  before relying on any of the items below. `GET /app-info` lists the server's `version`
  and `features` (see docs/BOOKORBIT_API.md); the options are checking
  those, falling back to today's behaviour, or a minimum server version. Not urgent while
  PBookOrbit has no stable release.
- Linked editions, left over from the first version:
  - Check on the device with real links: the download dialog's choices, opening another
    edition already downloaded, and deleting from a list row (every edition) and from
    Book info (the one shown).
  - The download dialog offers the first edition of each kind. Add a way to choose
    another there, rather than through the Editions list.
  - A view showing one library lists only that library's editions of a work in its rows.
    Every library's could be offered, at the cost of a request per work.
  - Ask BookOrbit to give each summary in `linked.books` its primary file, so a download
    needn't fetch the edition's details first.
  - A downloaded edition keeps the link info it had when downloaded until its Book info
    page loads it again. Refresh it when the list is reloaded.
  - Mark, in the Editions list, the edition it was opened from.
- Series units (BookOrbit 3.11): a series book can be a volume, chapter or issue
  (`seriesUnit`, run in `seriesVolumeIndex`). The Series order sections label by
  `seriesIndex` alone, so a manga series with "Vol. 1" and "Ch. 1" shows two "1"
  sections, and the offline sort in `PagedBookList::sortKey()` ignores units and puts
  specials with the volumes where the server puts them last.
- Hidden libraries (BookOrbit 3.9): users can hide libraries from Series. The
  all-libraries `/series` list leaves them out, but a series' books come from
  `/books/query`, which doesn't, so a series in a shown and a hidden library lists books
  from both where the web shows only the shown library's.
- Series and author cover versions (in BookOrbit after 3.12): `coverVersionByBookId` on
  series and `coverVersion` on authors. Once released, take series cover versions from
  them rather than the series' books (formats still need the lookup).

## Native EPUB sync

- [ ] Investigate the difference between session and server deltas with
  the same verified file and both resolved endpoints.
- [ ] Check cancellation and repeated wake without a web change on the
  InkPad. See [device observations](docs/READER_FINDINGS.md).
