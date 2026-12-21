# ADR-015 Hand off EPUB launches to the native reader and verify wake jumps

Status — Implemented on the tested InkPad firmware.

## Context

Books often open from the PocketBook library. A client started later misses
reader events. Passing a position to an already open book repeatedly left
the old page visible. A successful launch can return zero while the new
task is still starting.

## Decision

Offer a reversible, device-wide EPUB association. Bundle and maintain the
starter in the client. A single foreground or background owner handles
network requests. The starter can fall back to a normal native launch.
An explicit position bypasses the normal comparison to avoid recursion.
Read firmware databases in read-only mode.

When the suspend counter advances with an open reader, allow five seconds
of awake time for the same reader to regain focus. Show the cancellable
check once on the first foreground comparison in that window. A delayed
sample, focus change or reconnect alone cannot start a new window.

Reuse the target the user selected. Give focus back to the reader before
closing the matching task. Verify closure and foreground ownership
before reopening. For either return code 0 or 1, require the matching
book task and subtask in the foreground. Retain the last device value and the accepted target
until the reader saves a different position. A later web change must
still reach the choice dialog.

## Consequences

The task check proves which book is active. Only observation on the
device verifies the visible text. Timeouts keep the conflict open.
Automatic startup depends on the selected EPUB handler. Per-book
overrides and other firmware require separate testing.

## Evidence

[Starter](../../src/epub-handler.sh) · [Task checks](../../src/core/wakereader.h) ·
[Handoff](../../src/core/epublaunch.cpp) · [Device findings](../READER_FINDINGS.md)
