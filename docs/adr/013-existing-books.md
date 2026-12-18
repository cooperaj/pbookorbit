# ADR-013 Match existing files conservatively

**Status** Accepted

## Context

Users may already have books copied by KOReader or another reader. A shared
title can refer to several editions. A metadata rewrite can also change the
name and hash of a copy that the user recognises.

## Decision

First check KOReader's saved mapping for the server and an unchanged file.
Otherwise narrow candidates by format and title in the filename, then try
the partial MD5 and finally the filename. Keep the best uncertain candidate
separate. Count it as unmatched in the current dialog.

## Consequences

Confirmed matches become available without another download. Some older
copies remain unassociated. A future review screen can present suggestions
without silently assigning a file to the wrong edition.

## Evidence

[Find books](../DOWNLOADS.md#find-books-on-this-device) ·
[Matching logic](../../src/core/bookfinder.cpp) ·
[Results dialog](../../src/qml/FindBooksDialog.qml)
