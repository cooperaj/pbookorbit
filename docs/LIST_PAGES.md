# List pages

## The frame

Every list in the app shares one frame, `ListPage` (`src/qml/ListPage.qml`). It's a
ListView whose header is the sub-toolbar (when the page has a `ListQuery`) and an error
line, with a scrollbar, jump rail, page buttons, spinner and empty state over it. A page
opened over the views gives it a `title`, shown in a `PageHeader` with a back button.

It asks for rows as they come into view with `rowsWanted(first, last)`. It takes its sort
and filter labels, and the rail's direction, from its query, and goes back to the top
whenever the query changes.

A new sort or filter keeps the old rows until the server's first page arrives, and
everything that goes with them changes in the same frame, so the screen updates once. A
book list holds its new rail sections until then (`PagedBookList::showJumpSections()`).
After a tap on the sort icon, the icon keeps its pressed look and old direction, and the
rail its old order (`sortIconHeld`).

## Queries

A `ListQuery` has `sorts`, each `{name, field, descending}`, and gives the chosen
`sortField` and the content type's `formats` for the request. Its `filter` holds the
content type and Downloaded only: `bookOrbit.filter`, or search's own. Ebooks and
Audiobooks are checkboxes, and the last one ticked can't be unticked.

A query with `hasLibraries` adds a Libraries section above them (radio buttons, plus All
libraries with `allLibraries`) when the server has several libraries and can be reached.
Its filter button then names the library, or says Library while the libraries are
fetched. It sends `libraryChosen(id)` and leaves the view to act on it.

## Book and group pages

Two components extend the frame with their own row:

- `BookListPage` has a `BookRow` per book and reports taps and holds. The library, a
  books-of page (an author's, series' or collection's books) and the search results use
  it.
- `GroupListPage` has a `GroupRow` per group and reports taps. The Collections, Series and
  Authors tabs and an author's series use it. Collections also reports holds on the user's
  own collections, and has a New collection row above the list (`ListPage`'s `topRow`).

`RowMenu` is the menu that holding a row opens, with the frame on the row, the fade around
it and the arrow. `BookMenu` and `CollectionMenu` fill it.

`CollectionList` makes, renames and deletes collections, and adds and removes their books,
on the server. Offline none of this is offered. It says when a change is done and
`main.qml` loads the list again if the Collections view is open. `NameDialog` asks for a
collection's name and `AddToCollectionDialog` which collection a book goes in. Both are a
`FormDialog`, which stays open until the server answers, so a name already used can be
changed.

### Favourites

`Favourites` (`src/core/favourites.h`) keeps the user's favourite books in a collection, as
BookOrbit has no favourites. It's named with the system's word for them ("Favorites" in
English), private, with the `Heart` icon. The app makes it for the first favourite and
deletes it with the last one. If the user already had a collection with that name, the app
uses it but never deletes it. The id of the one the app made is saved, so it's still found
after the system's language changes. On a second device in another language, or after
signing in on one where the app didn't make it, only the name counts.

Its book ids load once the app is connected, and again when the Collections list looks up
its books. The heart on a row, the book menu's Add to or Remove from Favorites and the heart
on Book info all check them with `hasAny()`. They're saved with the other collections' for
offline. A row is a favourite if any of its editions is.

A change shows at once and waits in the `favouriteChanges` setting until the server has it,
which offline is once the app is next open and connected. The app loads the server's
favourites first, drops the changes it already has, then sends the rest:

- Books are added one to a request, as BookOrbit refuses them all if one has gone. A
  Favorites collection is looked for again, then made, if there's none.
- Books are removed last, together. The app's own collection is deleted if that empties it.
- Without a reply, the change waits for the next connection. A book that's gone is dropped.
  After any other error, a change made offline is tried again at the next load, and one made
  online is undone and the user told.
- If the favourites don't load, nothing is sent.

Offline, the Collections list and the Favorites list include the waiting changes. A first
favourite made offline has only its heart until its collection is made.

Series and authors take the content type and Downloaded only (`GroupList::setQuery()`),
keeping the groups with matching books and counting only those. Filtering by format needs
every group's books looked up, so the spinner stays until then. Downloaded only uses the
downloaded books in the list's library.

A book's Editions list is a books-of page too, with the field `editions` and the book's
id. Its rows come from the book's details, not a query: the book itself, and a row for
each of `linkedBooks` (a downloaded edition's own record if it has one), in BookOrbit's
order and named by their edition label in place of the series (`BooksOf::showEditions()`).
It filters them on the device by library, content type and Downloaded only, has no sorts
(so no sort button) and isn't cached. It starts on the library of the view it was opened
from.

`BooksOfPage` extends `BookListPage`, and `AuthorSeriesPage` extends `GroupListPage`, each
adding a title and model.

![ListPage, what it's given, the two lists and rows that extend it, and the pages built on them](images/list-pages-components.svg)

## Rows

`BookRow` and `GroupRow` both extend `ListRow`, the row layout, and fill its picture with
`Cover`: a group shows two, an author their `AuthorPortrait`. Both draw a `CoversImage`,
the cached cover or photo, which is asked for again when its download arrives.

## Spinner and empty state

The page that owns a list decides when its spinner and empty state show and what the empty
state says (`loading`, `empty`, `emptyTitle`, `emptyText`, with `offlineText()` for the
offline sentence). `GroupListPage` decides when for every group list, from `loaded`. An
error with no rows always shows as "Something went wrong".

## Search

`SearchPage` contains a `BookListPage` for its results, without sections and so without a
rail. Its sub-toolbar shows with the results, not over the recent searches.

A search ends on going back, opening a book or signing out, which resets its query. Pages
opened from the results keep it.

## Pages in main.qml

In `main.qml`, each list page has a `ListQuery` of its own, and `frontPage` is the first
visible page, checking the pages opened over the views before the footer's views. The
page-turn keys page its `pageButtons`, the sort and filter menus are placed by its `list`,
and they show its `query`, or the library's for a page without one.

A filter change bumps a revision: `filterRevision` for the lists' filter, `searchRevision`
for search's. Going online or offline does too, for a filter that isn't Downloaded only.
The change applies to the front page's query if it uses that filter. Any other query
applies it when its page is next in front, so hidden lists don't reload.

One set of menus (each page's `menus`, a `ListMenus`), the faded overlay and the book menu
serve every list page. One `RailLayout` (`railLayout`) puts every rail's letters at the
same height.

![Each page in main.qml with its ListQuery, and what frontPage feeds](images/list-pages-in-main.svg)

## Where they're tested

The frame is tested once, in `tests/qml/components/tst_listpage.qml`, and what each list
adds in `tst_booklistpage.qml` and `tst_grouplistpage.qml`. The rows are tested in
`tst_listrow.qml`, `tst_bookrow.qml`, `tst_grouprow.qml` and `tst_cover.qml`. A view's
feature file tests only what it wires itself: what it loads, its sorts and texts, and what
a tap opens.
