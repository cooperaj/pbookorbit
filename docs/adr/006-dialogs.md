# ADR-006 Render application dialogs in QML

**Status** Accepted

## Context

The download flow needs responsive progress, cancellation and retry controls.
In emulator trials, InkView's synchronous dialog froze the Qt app. Its
asynchronous dialog drew over stale content and ignored button presses.

## Decision

Use the shared QML `SystemDialog` for application prompts and progress.
Keep these controls in the same scene and event loop as the page underneath.
Use PocketBook conventions for their appearance.

## Consequences

The app owns dialog layout, text scaling and interaction. Tests can drive
the actual controls offscreen. Firmware-owned interactions such as the
Wi-Fi chooser still use the corresponding device service.

## Evidence

[InkView experiments](../../NOTES.md#inkview-dialogs-from-qt) ·
[SystemDialog](../../src/qml/SystemDialog.qml) ·
[DownloadDialog](../../src/qml/DownloadDialog.qml)
