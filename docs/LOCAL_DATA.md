# Local data

## The database

Data lives in an SQLite database, `pbookorbit.db`, in the system config folder:
`/mnt/ext1/system/config` on the device, `build/pbookorbit/<sdk>/pc/system/config` in the
emulator. Set `PBOOKORBIT_DB` to use a different file, for example in tests. With the
device plugged in, `sqlite3 <mount>/system/config/pbookorbit.db` opens it from a PC.

| Table | Holds |
|---|---|
| `settings` | Key/value settings (below) |
| `books` | BookOrbit books by id, as their list entry in JSON |
| `book_files` | Files on the device (`path`) and their book (`book_id`), downloaded or found |
| `book_details` | Those books' full details (`GET /books/:id`), saved when a book downloads and whenever its Book info page loads them. `Details` remembers the last 10 books' details it fetched, so a download saves those without asking again |
| `authors` | Authors by id, with the authors list's entry and their details (`GET /authors/:id`) as JSON, each saved when fetched |
| `collections`, `collection_books` | The user's collections in order, and each one's book ids, newest first |
| `list_cache` | What each list last showed |
| `group_details` | What looking up a series', collection's or author's books found |

`books.data` is JSON so that new fields don't need a schema change. `title` and `series`
are generated columns for querying. Add more with `ALTER TABLE books ADD COLUMN ...
GENERATED ALWAYS AS (json_extract(data, '$.field'))`.

Only downloaded books are cached at the moment. Their entries are replaced whenever they
appear in a list fetched from the server, so status and progress stay current. Deleting a
book's files leaves its cache entry in place.

## Settings

| Key | Value |
|---|---|
| `serverUrl`, `username`, `refreshToken` | The session |
| `libraryId` | The library the book list showed last |
| `seriesLibraryId`, `authorsLibraryId` | The libraries chosen for Series and Authors; absent for every library |
| `hideEbooks`, `hideAudiobooks`, `downloadedOnly` | 0/1, the filter every list shares |
| `accent` | The BookOrbit accent colour |
| `recentSearches` | JSON array |
| `findBooksOffered` | 0/1 |
| `favouritesMade` | JSON array of the server, username and id of the favourites collection the app made |
| `favouriteChanges` | JSON array of the server, username and favourites waiting to be sent, `+` or `-` and the book's id. Absent with none |
| `diagnosticsLogging` | 0/1 |

Signing out forgets everything from `serverUrl` to `downloadedOnly`.

## Cached lists

`list_cache` keeps each list's last rows as JSON, by name:

- `library:<libraryId>`, `collections`, `series` and `authors`
- `booksOf:<field>:<values>` for an author's, series' or collection's books

Series, authors and books-of names end with `:<libraryId>` when they show one library.

A list shows these rows when first opened, until the server's arrive. A book list keeps
its first two screens of rows, with its sort and filter, and shows them only for the same
sort and filter. The 20 most recently loaded books-of pages are kept.

## Group details

`group_details` keeps what looking up a series', collection's or author's books found, by
kind and id. The kinds are `series`, `collections` and `authors`, with `:<libraryId>` for
one library's, since counts differ by library. Each entry has:

- the count, with a work's linked editions counted once
- the formats and the cover versions
- each book's formats, so a filtered list shows at once, before the lookups
- a collection's authors, and an author's books' series (for their info page)

Only rows that have been on screen are looked up, once each time their list loads,
starting with those in view. Series and authors are looked up about twenty to a request,
collections one at a time, since books don't say which collections they're in; a
collection's lookup also saves its book ids to `collection_books`, as does adding or
removing a book. Filtering authors by
format needs every author's books, so choosing Ebooks or Audiobooks looks them all up.

Rows show the saved details until a lookup replaces them, and keep them if it fails. Once
a whole list has loaded, the details of rows no longer in it are deleted. `list_cache` and
`group_details` are cleared on signing out.

## Covers and photos

Covers and author photos are cached in `/mnt/ext1/system/cache/pbookorbit-covers`, named
`<book id>` or `author-<author id>`. Each has the download as it came,
`<name>-<version hash>-source`, and a PNG for each size drawn,
`<name>-<version hash>-<width>x<height>.png`. A name's files go in one of 256 folders,
`00` to `ff`, from a hash of the name, so no folder holds too many files and a cover's
versions are together.

Only one version is kept: a new download deletes the other version's files. Versions are
handled like this:

- A cover asked for without a version (the series list has none) uses whichever version
  was downloaded. A download without a version never replaces one with a version.
- A version deleted during the session, but still asked for by a list not yet refreshed,
  is served from the newer download, so two lists can't keep fetching it from each other.
- Offline, a cover or photo not cached at the size wanted is scaled from the download, or
  the largest cached copy of any version, and saved under that version's name. The current
  version is then still fetched once online.

![What asks for a cover or photo, how Covers answers, and how a download reaches the screen](images/cover-cache.svg)

## Reading dates from the system's library

BookOrbit's list entries have no last read date. For downloaded books, the Recently read
sort uses when the system's reader last opened each book's files, or its audiobook player
last played them. Books are newest first, then the books never opened by title. The
sections are by day, month or year, chosen as the server's jump buckets choose them
online: the finest unit whose span fits in 64 sections, one of them kept for "Never".

These dates are not the server's. The stock reader does not send reading to BookOrbit,
so the server's Recently read order can differ from the offline order.

The dates come from the firmware's library database,
`/mnt/ext1/system/explorer-3/explorer-3.db`, and the player's,
`/mnt/ext1/system/config/audiobooks/audiobooks.db`. Both are read only, and only on
firmware whose schemas have been checked: 6.10 and 6.11, and 6.12 on trust until a device
confirms it, by `GetSoftwareVersion()` (see
`src/core/systemlibrary.h`). Either database is used if the other can't be read. With
neither, or on other firmware, the sort is by title with no sections.

The firmware version is in the log at startup. NOTES.md has the schemas.

## Native reader sync

The [reader sync client](READER_SYNC.md) keeps state in its own SQLite database.
`epub_sources` binds a downloaded path to an account and BookOrbit file ID.
`reader_checks` stores the comparison state for that path, namespace and
PocketBook profile. This includes the last common CFI, provisional jumps,
conflict flags and file verification data. `reader_sessions` holds pending
intervals with stable IDs for retry. Removing the underlying file record
cascades to its dependent sync rows. The account switches and device EPUB
association have different scopes. See [ADR-016](adr/016-reading-sessions.md)
for retention rules. The reader opens the firmware library read-only.
