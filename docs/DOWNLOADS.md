# Downloads and existing books

## Downloads

Ebooks download to `/mnt/ext1/Books` and audiobooks to `/mnt/ext1/Audio Books`. After each
download the app asks the system to rescan, so the book appears in the system library.
Ebooks open in the system reader, and audiobooks in the Audiobooks app
(`/ebrmain/bin/audio_books.app`).

BookOrbit keeps an audiobook either as one file (an `.m4b`, say) or as several, one per
track: book files with the role `content` (the first one `primary`), listed in track
order. A book in several files downloads whole: every file in the chosen audio format, one
after another, into a folder of its own, `Audio Books/<title>/`, under the server's names.
If those names don't sort in track order (numbers by value), each gets its position in
front (`1 - <name>`, zero-padded to as many digits as the track count has). The download
dialog's size is that of all the tracks, and the book is recorded, and the library scan
asked for, only once all of them are saved. A failure or Cancel removes the tracks saved
so far and the folder; an empty folder of the book's name is used again. To open such a
book the player is first given all its tracks to add, as one book; it then plays from the
first once its database (`audiobooks.db`) lists it, or after 5 seconds where that can't be
read. Given only the first track, the player would make a book of it alone (see NOTES.md).
Deleting the book removes the folder once it's empty. Find books on this device reads a
track's folder name as part of its name, so tracks match their book by title.

A list row stands for a work, and offers each format its linked editions have. A list
item only names an edition's formats, so the dialog fetches that edition's details
(`BookEditions`) before it can give the size or download, and a press while they load
waits for them. Where a kind is in several editions, the dialog takes the first in
BookOrbit's order and names it ("Full Cast, MP3, 581.7 MB"). Book info downloads the
edition it shows. Deleting from a list row deletes every downloaded edition of the work,
and from Book info only the edition shown.

![A download from the dialog to the file, and what follows it](images/download.svg)

## Find books on this device

"Find books on this device", in the header menu, scans Books, Audio Books and Downloads for
files the app hasn't recorded, such as books downloaded with KOReader. It marks the ones in
the library as downloaded. A file matches a library book if, checked in order:

1. KOReader's BookOrbit plugin, if installed, lists it for this server in its state file
   (`bookorbit_sync_state*.lua` in `applications/koreader/settings`), and the file hasn't
   changed.
2. Its partial MD5 matches a library file's. This is KOReader's hash
   (`util.partialMD5`), which BookOrbit stores for every file.
3. Its file name matches a library file's.

For 2 and 3, the candidates are books in the same format whose title appears in the file
name.

A file that has candidates but matches none of them is kept as an unsure match, with the
best candidate. An example is an older copy of a book whose file BookOrbit has since
rewritten with new metadata, changing its hash and name. Unsure matches are only logged
for now: the dialog says how many books it matched, and unsure ones count as not matched
until there's a list to confirm them in (see TODO.md). See `src/core/bookfinder.h`.

## Existing EPUBs and reading progress

An existing download match is a candidate for [native sync](READER_SYNC.md).
Use **Reading progress** to verify a previously unlinked copy. PBookOrbit
can fetch a comparison copy and check the complete file without replacing
the original. An ambiguous edition or mismatched content prevents sync.
See [ADR-014](adr/014-native-epub-progress.md).
