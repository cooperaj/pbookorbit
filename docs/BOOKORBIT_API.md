# The BookOrbit API

BookOrbit's API isn't documented. This comes from its source (`server/src/modules/`, types
in `packages/types/src/`), its web client (`client/src`) and testing against a server. Last
checked against BookOrbit 3.12.0.

- Base URL: `<server>/api/v1`
- Pages are numbered from 0, in query bodies and query strings alike.
- `GET /app-info` returns the server's `version` and `features`, the names of optional API
  parts it supports (listed in `packages/types/src/app-info.ts`, since 3.3). BookOrbit's
  own apps check these before using newer fields; this app doesn't yet.
- Errors are in NestJS format: `{"statusCode": 401, "message": "Invalid credentials"}`,
  where `message` may also be an array.

## What the app uses

Once the app has an access token, it sends it with each request. The sections below give
the details.

| Request | Used for |
|---|---|
| `POST /auth/login` | Signing in |
| `POST /auth/refresh` | A new access token, at start and after a 401 |
| `POST /auth/logout` | Signing out |
| `GET /libraries` | The library menu, at start |
| `POST /libraries/:id/books` | A library's books, search, series' and authors' books, the books of the Series and Authors lists' rows, and Find books |
| `POST /books/query` | The same in every library |
| `POST /libraries/:id/books/jump-buckets` | The A-Z rail, and the sections of the Recently read sort |
| `GET /books/:id` | Book info, a book's editions, the files of an edition to download, and Find books' check of a file's hash |
| `GET /books/:id/thumbnail` | Covers |
| `GET /books/files/:fileId/download` | Downloads |
| `GET /collections` | Collections |
| `POST /collections`, `PATCH /collections/:id`, `DELETE /collections/:id` | Making, renaming and deleting a collection |
| `POST /collections/membership` | Add to collection's list, and which have the book |
| `POST /collections/:id/books`, `DELETE /collections/:id/books` | Adding a book to a collection, and removing one |
| `POST /collections/:id/books/query` | A collection's books, and the details of its row in Collections |
| `POST /collections/:id/books/jump-buckets` | A collection's A-Z rail |
| `GET /series` | Series, and an author's series |
| `GET /authors` | Authors |
| `GET /authors/:id` | Author info |
| `GET /authors/:id/thumbnail` | Authors' photos |
| `GET /user-preferences/theme` | The accent colour |

The app doesn't use `GET /app-info` or the `/koreader/` endpoints.

## Sessions

`POST /auth/login` with `{"username", "password", "clientKind": "native", "deviceLabel"}`
returns `NativeCredentials` and the user. The app's `deviceLabel` is "PocketBook" and the
device model, at most 100 characters. The reply:

```json
{"accessToken": "...", "accessTokenExpiresAt": "...", "refreshToken": "<64 hex>",
 "refreshTokenExpiresAt": "...", "sessionId": 17, "user": {...}}
```

`clientKind: "native"` returns the refresh token in the body. Without it the server sets
browser cookies instead.

- Access tokens last about 15 minutes. Send them as `Authorization: Bearer <accessToken>`.
- Refresh tokens last 7 days. `POST /auth/refresh` with `{"refreshToken"}` returns new
  `NativeCredentials` with a new refresh token, and the old one stops working shortly
  after. Always save the new one, and never run two refreshes at once.
- `POST /auth/logout` with `{"refreshToken"}` ends the session.
- Login is limited to 5 attempts a minute.

On a 401 the client refreshes and retries the request once.

## Libraries and books

- `GET /libraries` returns the user's libraries, `[{id, name, bookCount, ...}]`, in the
  user's order. Here and on collections, series and authors, `bookCount` counts every
  record and `workCount` counts linked editions once.
- `POST /libraries/:id/books` takes a `BookQuery` (`packages/types/src/query.ts`) and
  returns a page of books:

  ```json
  {"sort": [{"field": "addedAt", "dir": "desc"}], "pagination": {"page": 0, "size": 20},
   "q": "optional search text", "filter": {"optional": "GroupRule"}}
  ```

  The response is `{items, total, page, size}`. Items include `id`, `libraryId`, `title`,
  `authors`, `seriesName`, `seriesIndex`, `files: [{id, format, role, sizeBytes}]`,
  `hasCover`, `coverVersion`, `readingProgress` and `readStatus`. Sort fields are listed
  in `StaticSortField`. The app sorts by `addedAt`, `title`, `author`, `lastReadAt` and
  `seriesIndex`, and in collections by `collectionOrder`. Its book lists send
  `collapseLinked: true`.
  - A filter is a group of rules:
    `{"type": "group", "join": "AND", "rules": [{"type": "rule", "field", "operator", "value"}]}`.
    The app uses the `includesAny` operator on `series`, `author` and `format`, with a
    list of names or formats as the value.
  - `seriesMemberships` lists every series the book is in. `seriesUnit` says whether it's
    a `volume`, `chapter` or `issue` (or null), and `seriesVolumeIndex` is the run a
    chapter or issue belongs to. The server's `seriesIndex` sort orders by these, with
    specials (no unit or number) last. Units and runs arrived in 3.11.
  - Books can be linked as editions of one work, such as an ebook and its audiobook. A
    linked book has `linked`, `{groupId, books, memberCount}`, with `books` the
    summaries of the others in its group; `GET /books/:id` has `linkedBooks`,
    `linkGroupId`, `linkIsLead` and `linkSelf` (the book's own summary). Lists keep every
    edition unless the query sets `collapseLinked`, which every book list in the app does,
    so a work is one row. Servers advertise this as the `book-links` feature (3.7), and
    edition names as `book-editions` (3.10). No query rule matches book ids or link
    groups, so a work's editions can't be listed from the server. The Editions list is
    built from `linkedBooks`.
- `POST /books/query` takes the same query across every library the user can see. It has
  no jump buckets, and its title order uses a sort title the items don't include, so
  lists from it sorted by title or author have no A-Z sections.
- `POST /libraries/:id/books/jump-buckets` takes the same query plus `maxBuckets` (8 to
  64) and returns `{buckets: [{key, label, index, isUnknown}], kind, granularity}`, each
  bucket's `index` being its first row.
  - Letter sorts give the A-Z rail's sections.
  - Date sorts give `kind: "temporal"` buckets by day, month or year (`granularity`, the
    finest that fits), in the user's time zone, with an `isUnknown` bucket last for books
    with no date.
  - List entries have no last read date (`lastReadAt` is the latest reading session
    start or saved progress across the book's files), so these buckets are the only way
    to section the Recently read sort.
  - The `seriesIndex` sort has no buckets (400, "jump buckets are not available for
    this sort").
- `GET /books/:id` returns a single book in full, including each file's `filename` and
  `fileHash`.
  Servers with linked editions (since November 2026) add `linkedBooks`: the other books
  linked to it that the user can see, each `{bookId, libraryId, libraryName, title,
  formats, mediaKind, status, isLead, editionName, publisher, publishedYear, narrators,
  coverUpdatedAt, progress: {percentage, finished}, lastReadAt}`. A summary has no file
  ids or sizes, so the app fetches an edition's details before downloading it.
  `bookrecords::editions()` (`bookOrbit.editions()`) names and orders a work's editions
  as the web client's `editionLabels()` and `sortEditions()` do. The Edition field on
  Book info and the Editions list use it, and `bookrecords::editionRow()` makes an
  Editions list row, from a summary where the device has no record of the edition.
- `GET /books/:id/thumbnail` returns the cover. The app keeps one copy per `coverVersion`
  (an edition summary's `coverUpdatedAt`).
- `GET /books/files/:fileId/download` downloads a file.

## Collections

- `GET /collections` returns the user's collections and other users' public ones, in the
  user's order: `[{id, name, icon, displayOrder, bookCount, ...}]`.
- `POST /collections/:id/books/query` and `.../jump-buckets` work like the library
  equivalents, with an extra `collectionOrder` sort.
- `isOwner` in a collection says whether it's the user's own. The server refuses changes to
  others' (403).
- `POST /collections` with `{name, icon}` makes one. `icon` is required: a Lucide icon name,
  as the web client shows, or `custom:<slug>`. The app sends `Library`, or `Heart` for the
  favourites. `isPublic` is false if left out.
- `PATCH /collections/:id` with `{name}` renames one. A name the user already has gets 409,
  here and when making one. The server doesn't trim names, and takes up to 255 characters.
- `DELETE /collections/:id` deletes one, with an empty reply (204). Its books stay.
- `POST /collections/membership` with `{bookIds}` returns the user's own collections, each
  with `memberCount`, how many of those books are in it.
- `POST /collections/:id/books` and `DELETE /collections/:id/books`, both with `{bookIds}`,
  add and remove books. Linked editions are separate books here: the app adds the edition a
  row shows, and removes every edition the row stands for. Both return the collection with
  its new `bookCount`. If any of the books is gone, or not the user's to see, neither changes
  anything and the reply is an error (404 for one that's gone).
- There are no favourites in the API, and books in a list don't say which collections
  they're in. The app keeps favourites in a collection (see LIST_PAGES.md, Favourites).

## Authors and series

- `GET /authors?libraryId=&sort=name&order=asc&page=&size=` lists a library's authors, or
  every library's without `libraryId`.
- `GET /authors/:id` returns one author, including `name`, `sortName`, `description`
  (plain text), `bookCount`, `birthDate`/`birthYear`, `deathDate`/`deathYear`, `website`,
  `genres` and `imageUrl`.
- An author's `imageUrl` in the authors list is
  `/api/v1/authors/:id/thumbnail?t=<version>`, or null if they have no photo. The app
  downloads the photo with the token, and keeps one copy per version.
- The app always asks for authors and series with `sort=name&order=asc`.
- `GET /series?libraryId=&sort=name&order=asc&page=&size=` lists a library's series, or
  every library's without `libraryId`. Each has `libraryNames` for the libraries it's in
  and `coverBookIds` for its covers, but no cover versions, formats or linked
  editions. The client gets those from the series' books: `POST /books/query` (or the list's
  library's) filtered on `series includesAny [names]`.
- `GET /series?libraryId=&author=<text>` lists series with any author whose name contains
  the text, ignoring case. `author=Martin` matches every Martin, so the client filters to
  series whose `authors` include the exact name.

## Preferences

- `GET /user-preferences/theme` returns `{settings: {theme, accent, ...}}`, or
  `{settings: null}` if the user has never synced their theme. The app reads the accent
  colour from it.

## File reading progress

[Account sync](READER_SYNC.md) defaults to off. It checks the authenticated
download against the file ID and sampled fileHash from `GET /books/:id`,
then reads `GET /books/files/:fileId/progress`. For supported EPUBs, an
eligible local update goes through Session to `POST /books/files/:fileId/progress`
with `cfi` and numeric `percentage` in the range 0–100. The client verifies
both fields with another GET. On a fresh launch, a verified server-only
change may open automatically. Applying a change to an open book on wake
requires a choice. The native reader receives a numeric CFI after local
resolution. A timestamp alone never authorises a write.

The server may return a CFI with element IDs. The client verifies these
against the EPUB before using the numeric path. A missing CFI in a
non-empty progress record is ambiguous. The API has no atomic check
against the previous position. See [the decision record](adr/014-native-epub-progress.md).

## Reading sessions

After separate account consent, `POST /books/files/:fileId/sessions`
sends a stable `sessionId`, ISO timestamps `startedAt` and `endedAt`,
integer `durationSeconds`, `sessionType` set to `read`, positive
`progressDelta` in percentage points and `endProgress` on a 0–100 scale.
BookOrbit accepts only `ios`, `watchos` and `android` as explicit client sources.
PBookOrbit omits `source`, so BookOrbit defaults it to `web`. The device
label sent at sign-in belongs to the login session.
Retries use the original session ID. A 204 response can also indicate a
duplicate. To check the reading log use `GET /books/:bookId/sessions`
with the book ID. The position and session endpoints are independent.
