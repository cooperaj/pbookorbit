# ADR-012 Package updates by chip and firmware with binary rollback

**Status** Accepted

## Context

PocketBook devices use different chips and firmware libraries. A release
can support several combinations. A failed upgrade must leave a way to
launch the previous application.

## Decision

Build a ZIP per SDK with the shell launcher and the application binary.
Select the newest compatible SDK for the installed chip whose firmware
target does not exceed the device firmware. For example, with 6.10 and
6.12 packages, B288 and B300 devices on firmware 6.11 select 6.10. The
InkPad One needs the RK3566 hard-float binary and its own 6.11 package.

Check the downloaded ZIP against the SHA-256 digest published by GitHub.
Install the launcher and stage the binary separately. The launcher retains
the previous binary and restores it if the new process exits with a nonzero
status in under 30 seconds.

## Consequences

The release must include assets for older devices to keep receiving updates.
Rollback covers the binary only. A later crash or a clean early exit does
not trigger it. Headless update tests simulate device calls, so exercise
the launcher on hardware too.

## Evidence

[Installation](../../README.md#installation) · [Release targets](../../Makefile) ·
[Packaging](../../scripts/release.sh) · [Updater](../../src/core/updater.cpp) ·
[Launcher](../../src/launcher.sh) · [Update tests](../../tests/unit/updates/tst_updates.cpp)
