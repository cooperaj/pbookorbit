# ADR-016 Queue reading time separately and require positive progress

Status — Implemented with separate account consent.

## Context

The reader can save a position long after time measurement ends. A
position update may also reach BookOrbit before the corresponding
session. Standby, rereading and a remote jump can otherwise produce
misleading reading-log entries.

## Decision

Observe active intervals with wall and awake clocks. Exclude sleep and
long gaps. Keep provisional intervals in the client database with a
stable session ID, file, account and profile. Wait for a saved endpoint.
Allow nine seconds of awake time after confirmed closure for a delayed
save. A focus change alone does not start that deadline.

Send only intervals of at least ten seconds whose two resolved text
positions move forward and whose rounded percentages increase. Measure
against the start of that interval. Rebase after accepting a web jump.
Discard ambiguous intervals and time-only legacy records. Hold eligible
sessions during unresolved conflicts and reuse their IDs on retry.

## Consequences

Some reading time is deliberately omitted. A single delayed save cannot
establish individual progress across several intervals. The reported
delta may differ from the change between two server samples. A successful
session response does not itself confirm a position update.

## Evidence

[Clock handling](../../src/core/readertime.cpp) · [Queue](../../src/core/readersessions.cpp) ·
[Payload](../../src/core/readerpayload.h) · [Device findings](../READER_FINDINGS.md)
