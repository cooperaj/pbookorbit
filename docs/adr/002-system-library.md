# ADR-002 Read device history on supported firmware

**Status** Accepted

## Context

BookOrbit cannot tell when a local reader or player last opened a file.
The Era Color running 6.10 stores those times in separate SQLite databases.
Both remain in use while PBookOrbit runs.

## Decision

Gate queries on the firmware's major and minor version in `CHECKED_FIRMWARE`.
Open `explorer-3.db` and `audiobooks.db` with `SQLITE_OPEN_READONLY` and
match timestamps to downloaded file paths. Treat each database as optional.
The list includes 6.10 and 6.11.
The 6.11 assessment used indirect evidence. Confirm `files.storageid` on
hardware and check both schemas before enabling another firmware release.

## Consequences

The local last-read sort shows the most recently opened books first,
followed by books without timestamps in title order. On other firmware
or when neither database can be read, it falls back to title order without
date sections. Audiobook timestamps record playback start.

## Evidence

- [Database schemas and timestamp observations](../../NOTES.md#the-systems-library-database)
- [Firmware checks and queries](../../src/core/systemlibrary.cpp)
- [Local ordering and fallback](../../src/core/pagedbooklist.cpp)
