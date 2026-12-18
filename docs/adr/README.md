# Architecture decision records

These records describe choices in the current implementation. “Accepted”
means the app uses the approach. Device observations are specific to the
firmware and models in the [field notes](../../NOTES.md). See the
[tickets](../tickets/README.md) for outstanding verification and proposals.

| Decision | Related work |
|---|---|
| [ADR-001 Ask the resident scanner to update the system library](001-library-scan.md) | [DEV-03](../tickets/device.md#dev-03-verify-indexing-after-downloads-and-deletions) |
| [ADR-002 Read device history on supported firmware](002-system-library.md) | [DEV-02](../tickets/device.md#dev-02-check-the-library-databases-on-firmware-611-and-612) |
| [ADR-003 Register the launcher tile and task identity separately](003-launcher.md) | [DEV-04](../tickets/device.md#dev-04-check-the-home-screen-tile-in-day-and-night-modes) |
| [ADR-004 Delegate ebooks and audiobooks to device apps](004-opening-files.md) | [LIB-07](../tickets/library.md#lib-07-decide-which-book-actions-to-expose), [LIB-08](../tickets/library.md#lib-08-verify-access-to-the-other-format-after-downloading) |
| [ADR-005 Check for Wi-Fi recovery on user input](005-connectivity.md) | [LIB-03](../tickets/library.md#lib-03-keep-cached-rows-readable-after-a-failed-refresh) |
| [ADR-006 Render application dialogs in QML](006-dialogs.md) | [LIB-04](../tickets/library.md#lib-04-keep-controls-usable-at-twice-the-text-size) |
| [ADR-007 Adapt cover art and the BookOrbit accent to colour e-ink](007-colour.md) | [API-05](../tickets/bookorbit.md#api-05-use-cover-versions-supplied-with-groups) |
| [ADR-008 Combine PocketBook labels with bundled translations](008-language.md) | [LIB-06](../tickets/library.md#lib-06-align-the-names-of-newest-first-sorts) |
| [ADR-009 Compile bundled QML at build time](009-qml.md) | [DEV-05](../tickets/device.md#dev-05-measure-qml-startup-and-first-list-rendering), [DEV-07](../tickets/device.md#dev-07-compare-inkpad-one-qt-versions) |
| [ADR-010 Use a native BookOrbit session per device](010-session.md) | [LIB-10](../tickets/library.md#lib-10-offer-find-books-separately-for-each-server), [API-01](../tickets/bookorbit.md#api-01-decide-how-to-handle-older-servers) |
| [ADR-011 Separate cached list previews from offline downloads](011-offline.md) | [LIB-01](../tickets/library.md#lib-01-show-unopened-collections-offline), [API-04](../tickets/bookorbit.md#api-04-preserve-series-units-and-order-offline) |
| [ADR-012 Package updates by chip and firmware with binary rollback](012-releases.md) | [DEV-01](../tickets/device.md#dev-01-verify-startup-and-update-rollback), [DEV-08](../tickets/device.md#dev-08-verify-the-packaged-inkpad-one-build) |
| [ADR-013 Match existing files conservatively](013-existing-books.md) | [LIB-09](../tickets/library.md#lib-09-review-uncertain-matches-before-linking-files), [LIB-11](../tickets/library.md#lib-11-recover-metadata-from-local-files), [LIB-12](../tickets/library.md#lib-12-offer-a-safe-replacement-when-a-server-file-changes) |
