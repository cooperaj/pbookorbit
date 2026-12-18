# ADR-001 Ask the resident scanner to update the system library

**Status** Accepted

## Context

PocketBook exposes no documented library insertion call in the 6.10 SDK.
`BookReady` changes the current book and task metadata. Writing the reader's
database directly risks corrupting firmware-owned state. Starting
`scanner.app` separately can display a progress screen.

## Decision

After saving or deleting a download, `Downloads` sends `EVT_STARTSCAN` to
`OTHERTASKS`. It traces the request and logs “library scan finished” when
`EVT_SCANSTOPPED` arrives.

## Consequences

The app can finish a download without waiting for indexing. A successful
send does not prove that the scanner indexed a particular file. The emulator
has no scanner. On the Era Color running 6.10 the observed book was also
opened, so discovery of an unopened download still needs a device test.

## Evidence

- [Scanner alternatives and device observations](../../NOTES.md#getting-downloaded-books-into-the-system-library)
- [Downloads and the InkView event handler](../../src/core/downloads.cpp)
