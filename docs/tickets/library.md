# Library and local books

These tickets cover browsing, matching files and testing what readers see.
The checkboxes describe how to verify each outcome.

## LIB-01 Show unopened collections offline

[Collection lookups](../../src/core/grouplists.cpp) save membership in
`collection_books` for collections that have been in view. A user can download a book without ever scrolling
to one of its collections.

- [ ] Download a book belonging to two collections while only one has been
  in view. After an offline restart, both collections list the book.
- [ ] In [collection tests](../../tests/qml/app/tst_collections.qml), verify
  that unrelated books stay out and deleting the download removes it from
  both offline lists. Check that opening the tab still loads details lazily.

## LIB-02 Distinguish search failure from zero results

[SearchPage](../../src/qml/SearchPage.qml) omits `bookOrbit.search.error`
when configuring its results. [ListPage](../../src/qml/ListPage.qml) already
has a separate error state.

- [ ] A failed first page displays “Something went wrong” with the error.
  A successful empty query displays the appropriate no-results message.
- [ ] Add [search tests](../../tests/qml/app/tst_search.qml) for both cases
  and confirm a successful retry clears the previous error.

## LIB-03 Keep cached rows readable after a failed refresh

[ListPage](../../src/qml/ListPage.qml) places the raw server error between
the toolbar and existing rows. A header indicator could open the full message.

- [ ] Simulate a long HTTP 500 response over cached library, group and
  books-of lists. Keep the existing rows readable and selectable.
- [ ] Readers can open the full error and return to the same position.
  A successful refresh clears the indication. Check the
  [cached startup flow](../../tests/qml/app/tst_startupcache.qml).

## LIB-04 Keep controls usable at twice the text size

Fixed control heights can truncate labels. Try fitting the
[sub-toolbar](../../src/qml/SubToolbar.qml), headers, menu rows and
[buttons](../../src/qml/PillButton.qml) to their text.

- [ ] At normal and 2× text size, check long titles, selected filters and
  buttons in day and night modes. Labels remain distinguishable without
  overlapping neighbouring controls.
- [ ] Record the number of visible rows at both scales. Verify paging still
  reaches every row and the final row can be selected.

## LIB-05 Drag the jump rail and navigate date sections

[JumpRail](../../src/qml/JumpRail.qml) handles taps. Date sorts also need
the day or month boundaries supplied by [jump buckets](../../src/core/pagedbooklist.cpp).

- [ ] Drag across populated and empty entries. The selected section lands at
  the correct row and the first section still exposes the list header.
- [ ] Exercise day and month buckets in both sort directions. Retain tap
  behaviour and cover missing buckets in [rail tests](../../tests/qml/components/tst_jumprail.qml).

## LIB-06 Align the names of newest-first sorts

The [sort definitions](../../src/qml/main.qml) use “Date added” for books
and “Recently added” for groups. A group's date belongs to its latest book.

- [ ] Use consistent wording in menus and active sort labels across Library,
  Series and Authors. Update [translations](../../src/i18n/TRANSLATIONS.md).
- [ ] Verify the library still requests `addedAt` and both group tabs still
  request `lastAddedAt`, preserving the chosen direction.

## LIB-07 Decide which book actions to expose

[BookMenu](../../src/qml/BookMenu.qml) and [Book info](../../src/qml/BookInfoPage.qml)
already offer Open with for eligible files. Other PocketBook actions may
affect the device library, BookOrbit or both.

- [ ] Record which of Mark as read, Add to collection, Favourites and Select
  belong on each surface. Identify where each change would be saved.
- [ ] For each proposed action document offline behaviour, required permissions
  and any missing API support. Include existing Open with behaviour in the review.

## LIB-08 Verify access to the other format after downloading

A row tap opens a downloaded copy. [Book info](../../src/qml/BookInfoPage.qml)
already lets readers switch between ebook and audiobook and choose an action.
[Existing tests](../../tests/qml/app/tst_bookinfo.qml) cover individual actions.

- [ ] Start with only the ebook downloaded. Open Book info from the list,
  choose the audiobook, download it and verify the player gets the audio file.
- [ ] Repeat starting with audio. Verify the ebook opens in the reader and
  both files remain accessible offline. Record any step users cannot reach.

## LIB-09 Review uncertain matches before linking files

[FindBooksDialog](../../src/qml/FindBooksDialog.qml) counts
[BookFinder](../../src/core/bookfinder.cpp)'s uncertain matches as unmatched.

- [ ] Show each candidate's local path and proposed BookOrbit book. Allow
  individual and bulk acceptance or rejection, including across multiple pages.
- [ ] Confirm a mixed selection and restart. Only accepted candidates appear
  as downloads. Cancelling leaves uncertain files unlinked and intact.

## LIB-10 Offer Find books separately for each server

[BookFinder](../../src/core/bookfinder.cpp) uses one `findBooksOffered`
flag. An earlier offer can suppress discovery on a different server.

- [ ] With unrecorded files present, sign in to A, decline the offer and
  sign in to B. B offers discovery once. Returning to A does not repeat it.
- [ ] Extend [first-login tests](../../tests/qml/app/tst_firstlogin.qml)
  to cover this sequence, no eligible files and manual discovery from the menu.

## LIB-11 Recover metadata from local files

[File matching](../../src/core/bookfinder.cpp) can miss renamed or modified
copies. [Offline details](../../src/core/details.cpp) may lack saved fields.

- [ ] Document which titles, authors, series and identifiers the firmware
  exposes for EPUB and MOBI before choosing whether to parse OPF or EXTH.
- [ ] Test a renamed, modified file and a file with missing metadata.
  Available fields fill offline gaps. Ambiguous matches go to
  [review](#lib-09-review-uncertain-matches-before-linking-files).

## LIB-12 Offer a safe replacement when a server file changes

A differing partial MD5 can limit KOReader progress sync to percentages
and prevent highlight and bookmark sync. [Downloads](../../src/core/downloads.cpp)
must keep an existing local copy usable during replacement.

- [ ] Check whether `books/files` exposes a reliable hash, size or modification
  time. Document how to distinguish a changed file from insufficient evidence.
- [ ] Before opening a confirmed outdated file, offer the new copy and warn
  that reading positions and highlights may move. Declining, being offline
  or lacking reliable evidence still allows opening the local file.
- [ ] Download beside the original. Test cancellation, interrupted transfer
  and success in [download tests](../../tests/qml/app/tst_gettingbooks.qml).
  Only a complete replacement may supersede the original.

## LIB-13 Exercise reading status in a full emulator list

[Formatting tests](../../tests/unit/bookrecords/tst_bookrecords.cpp) cover
progress and completion. A full list also exercises [row layout](../../src/qml/BookRow.qml).

- [ ] Provide repeatable emulator data with unread, partially read and
  completed books, independent of a live account.
- [ ] Verify a percentage and “Completed” appear on the correct rows after
  scrolling away and back. Unread books show no progress.

## LIB-14 Refresh an open author page when details arrive

[AuthorInfoPage](../../src/qml/AuthorInfoPage.qml) listens to
`bookOrbit.authors`. A fast response can hide a broken connection.

- [ ] In [author tests](../../tests/qml/app/tst_authors.qml), delay the
  author's book lookup until the info page is visible. Release the reply
  and verify both formats and series appear without reopening the page.
- [ ] Switch authors before the delayed reply arrives and verify the first
  author's data never replaces the second author's details.

## LIB-15 Navigate non-Latin jump buckets

BookOrbit folds accented Latin letters into A–Z and keeps other scripts'
initials. [JumpRail](../../src/qml/JumpRail.qml) only maps # and A–Z.
Each CJK character has its own bucket and BookOrbit supplies no reading data.

- [ ] Exercise mixed Latin, Cyrillic and Greek titles, including accented
  letters. Keep online and local section labels consistent and verify that
  each available letter takes readers to the right section.
- [ ] Give the system alphabet priority when present. Compress secondary
  alphabets with dots on small screens and document the CJK fallback.
