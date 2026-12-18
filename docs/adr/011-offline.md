# ADR-011 Separate cached list previews from offline downloads

**Status** Accepted

## Context

Readers want a familiar list immediately on launch. A saved server row
does not establish that the device has a readable copy.

## Decision

Show compatible cached rows while the live query is pending. Replace them
with results for the current query, discarding late replies from older
queries. Offline, derive book availability from recorded downloads and
their files. Force the downloaded-only filter while offline and restore
the user's choice on reconnect.

## Consequences

Search and browsing remain useful without a connection. Local metadata
can be incomplete. In particular, collection membership comes from
`collection_books`, populated when the corresponding collection is looked
up online. Exercise startup, live refresh and offline restart separately.

## Evidence

[Cached lists](../LOCAL_DATA.md#cached-lists) · [Offline lists](../SIGNING_IN_AND_OFFLINE.md#lists-from-downloaded-books) ·
[Database](../../src/core/database.cpp) · [Startup tests](../../tests/qml/app/tst_startupcache.qml) ·
[Offline tests](../../tests/qml/app/tst_offline.qml)
