# How the code fits together

## Startup

On the device, `main.cpp` routes EPUB requests before creating the Qt window.
`core/readerservice.cpp` handles background sync and forwards requests to
the process that owns the session. `ui/readerdialog.cpp` runs the separate
InkView task for progress checks and position choices.

## Objects QML can see

`main.cpp` builds the long-lived objects and gives them to QML as context properties.

The largest, `bookOrbit` (`BookOrbitClient`), owns one object per job and keeps them in
step: the session, the filters, theme, recent searches, details, three book lists and four
group lists.
QML reaches them through it, as `bookOrbit.session.online` or `bookOrbit.collections.load()`.

Every request to the server goes through `Session`. Covers, Downloads and BookFinder take
the session rather than the whole client.

![The context properties QML sees, the parts of bookOrbit, and the one path to the server through Session](images/cpp-objects.svg)

Helpers without state are namespaces or plain functions: `bookrecords` (linked
editions, variants, format files, sort keys), `formats.h`, `network`, `systemlibrary`, `zip`,
`saveFile`, `LauncherFiles`, `einkcolors` and `accents`.

## Book lists and group lists

There are two kinds of list:

- **Book lists** (`PagedBookList`) load the server's results a page at a time as rows
  scroll in.
- **Group lists** (`GroupList`: collections, series, authors) load every row at once and
  sort them locally. As each row comes into view they look up its books, saving what they
  find in `GroupDetails`, which lists of the same kind share.

Both own a `BookListModel` and expose `model`, `error` and `jumpSections`, so `ListPage`
binds to either the same way. Each starts a new generation when its query changes and
ignores replies to older ones. Offline, each list builds its rows from the downloaded
books.

![The book list and group list classes and what each subclass adds](images/cpp-lists.svg)

## Libraries

`Session` holds the user's libraries and the book list's library: the one it used last
(`libraryId`) if the server still has it, otherwise the first. Saving it lets the book
list show that library's cached rows at startup, before the libraries are fetched. Find
books uses it too.

Every other list has its own library, or -1 for every library:

- Series and Authors: `GroupList::setLibrary()`, saved with `keepLibrary()`.
- An author's series, a books-of list and search: the `show()` or `setQuery()` argument,
  starting with every library each time.
- A collection: any library, since its books may be in several.

`Session::booksPath()` gives one library's endpoint or every library's (`/books/query`).
The series and authors endpoints take one `libraryId` or none, so those are the only
choices. A server with only one library always uses that library's endpoint
(`libraryToQuery()`), which has the A-Z sections.

Series and Authors wait for the libraries before loading, and forget a saved library the
server no longer has. Collections don't wait.

## Filters

`ListFilter` (`bookOrbit.filter`) holds the content type and Downloaded only. Every list
shares it, and it's saved. Search has its own, `bookOrbit.searchFilter`, which isn't
saved and copies the shared one at the start of each search.

## Requests

`Session` also holds the tokens, `online` and `busy`. A list request reconnects Wi-Fi if
it has gone idle, refreshes the access token when needed and retries once on a 401.
`request()` and `download()` don't set `busy`. `startStream()` refreshes the token first,
so it lasts through a large download.

![A list request's path through Session, and where it fails, waits or retries](images/cpp-requests.svg)

## Keeping the parts in step

| When | Then | Connected in |
|---|---|---|
| First frame drawn | `start()`: reload the library (with the query QML set) and theme, if a session was saved | `main.cpp` |
| `Session::started` | `start()`, after signing in | `BookOrbitClient` |
| `Session::libraryChanged` | The book list reloads, showing that library's cached rows meanwhile | `BookOrbitClient` |
| `ListFilter::changed`, online or offline | The filter applies to the list in front, and to the others using it when next shown | QML |
| `Session::ended` | `clearLists()`: database caches, `GroupDetails` and every list emptied, before QML's handlers run | `BookOrbitClient` |
| Back online | Group lists forget the rows they built offline | `BookOrbitClient` |
| `bookOrbit.setLocalBooks()` | Every list takes the downloaded books; local-only lists relist | QML |
| `Downloads::downloaded` | `Details::loadBook`, saving the book's details for offline | `main.cpp` |
| `Details::savedBooksChanged` | `Downloads::entriesChanged`, so downloaded lists show the latest status | `main.cpp` |

## Native reader sync

[Downloads](../src/core/downloads.cpp) exposes [ProgressSync](../src/core/progresssync.cpp)
to the [reading progress page](../src/qml/ReaderSyncPage.qml). A single owner
uses Session for the visible application and background work. The
[EPUB starter](../src/epub-handler.sh) exchanges a bounded launch request
and response with that owner. The native reader remains responsible
for rendering and saving positions. See [the sync guide](READER_SYNC.md)
for decisions, limitations and the independent reading-time queue.
