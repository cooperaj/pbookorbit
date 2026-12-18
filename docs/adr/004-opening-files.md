# ADR-004 Delegate ebooks and audiobooks to device apps

**Status** Accepted

## Context

PocketBook honours ebook file associations, including third-party readers.
On the Era Color running 6.10, `OpenBook` returned zero for an M4B file
even though the device reported “Unknown book type”.

## Decision

For ebooks, use `OpenBook` with `OB_ADDTOLAST | OB_WITHRETURN`. An explicit
reader choice sets the file handler before opening. For audiobooks, use
`OpenTask` with `TASK_MAKEACTIVE` to pass `--bookPlay <path>` to
`/ebrmain/bin/audio_books.app`.

## Consequences

Ebooks enter the system's recent list and the reader can return to
PBookOrbit. The selected handler also affects future opens from the system
library. The player can start or switch books in an existing task. The
emulator skips real ebook launches, so verify handoff on hardware.

## Evidence

- [Reader associations and player behaviour](../../NOTES.md#opening-books)
- [Format selection and handoff](../../src/core/downloads.cpp)
- [Emulator handling](../../src/core/openbook.cpp)
