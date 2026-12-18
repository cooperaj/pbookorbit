# ADR-003 Register the launcher tile and task identity separately

**Status** Accepted

## Context

Copying an app to the applications folder does not create its own launcher
tile. The task manager derives the name and icon independently. Its renderer
expects 8-bit grey pixels and distorts a bitmap expanded to 24 bits.

## Decision

Prefer the current launcher script or the installed script when started
directly. Fall back to the binary only when neither script is available.
Register `U_pbookorbit` in the launcher's `view.json`. On first insertion,
append the tile to the first group when available and attempt to preserve
the original file as `view.json.before-pbookorbit`. Save changes atomically.
Keep subsequent group choices and the user's `apps.json` shortcuts intact.

At startup use `SetTaskParameters` and `SetSubtaskInfo` for the display name.
Pass back the existing app name and supply an 8-bit grey icon via `NewBitmap8`.

## Consequences

The launcher picks up a new tile after a device restart. The Era Color test
confirmed the tile opens the app and the task name displays correctly.
Other screen sizes and night mode still need visual checks.

## Evidence

- [Tile configuration and icon sizes](../../NOTES.md#the-home-screen-tile)
- [Task manager observations](../../NOTES.md#the-task-manager)
- [Tile registration and task metadata](../../src/ui/launchertile.cpp)
