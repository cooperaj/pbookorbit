# ADR-014 Verify the EPUB before exchanging native text positions

Status — Implemented in the native sync client.

## Context

BookOrbit stores progress by file. Different editions of a book may have
different spines and text nodes. The same text can land on different
pages. Device and server clocks can disagree, and the server has no
atomic compare-and-set operation for progress.

## Decision

Require opt-in for each account. Bind the local file to its authenticated
download, file ID, hash and active reader profile. Check the downloaded
bytes and the current server edition. Resolve supported EPUB CFIs against
the verified text, including validated element IDs. Use the actual text
location as the reference for a jump. Derive a local percentage from text
lengths without a fixed page correction.

Compare local and server values with the last common position. Ask when
the history is ambiguous. For a populated server, require both a later
text position and an increased percentage at upload precision, even
after an explicit device choice. Only a verified empty server can be
initialised without a prior position. Use the existing native Session
and reject obsolete asynchronous replies. Read back writes.

## Consequences

The client cannot intentionally rewind a server position. Unsupported
files or ambiguous matches can still be read locally. A competing write
between comparison and POST remains possible. Readback detects a mismatch
but cannot recover an overwritten value.

## Evidence

[Comparison](../../src/core/progresssync.cpp) · [EPUB resolver](../../src/core/readerbook.cpp) ·
[Forward-only tests](../../tests/unit/readercompare/tst_readercompare.cpp) · [Device findings](../READER_FINDINGS.md)
