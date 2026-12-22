# Native PocketBook and BookOrbit sync

PBookOrbit can continue an EPUB at the position you reached in BookOrbit
and send your next saved position back. Reading time is optional.
The tested device is the InkPad Color 3 with firmware U743k3.6.10.2854
and the native WebKit EPUB reader. Other firmware versions, audiobooks,
PDFs, annotations and bookmarks are outside this feature.

## Setup

1. Install the regular B300 build and open PBookOrbit once. This installs
   or updates its bundled starter at `system/bin/pbo-epub.app`.
2. Sign in, open **Reading progress** (**Lesestand**) from the menu and
   enable **Sync this account**. Enable **Sync reading time** separately
   if you want sessions in the BookOrbit reading log.
3. Enable **Start with EPUBs** to start the background client when opening
   an EPUB from the PocketBook library. Restart the device after changing
   the association. An ordinary update only needs one normal app launch.
4. Open an EPUB downloaded for this account. For an older or existing
   copy, select it on the progress page and follow the verification prompt.
   A matching title alone cannot establish that the text positions agree.

The EPUB association applies to the whole device. The two sync switches
belong to the signed-in account and default to off. A saved per-book reader
choice may bypass the starter. With startup disabled, an already running
client can still observe books opened outside the app. It cannot reconstruct
reading time from a period when it was stopped.

## What to expect

| Event | Behaviour |
| --- | --- |
| Open an EPUB | A verified change on BookOrbit alone can be applied before the reader opens. If both sides changed or the baseline is uncertain, choose a position. Offline or on timeout the book opens locally. |
| Wake with a book open | The cancellable check appears once if the reader is active or regains focus within five seconds of a detected wake. A gap between samples alone does not trigger a check. A different web position prompts for a choice. Choosing BookOrbit closes the book and reopens it at that location. |
| Cancel the check | The current result is ignored. The next wake can check again. The shared network session stays available. |
| Turn pages, switch tasks or close the book | The client observes saved positions. The reader may defer writing them until it loses focus. A newer eligible device position can be sent and verified. |
| Close the cover | Suspension can stop timers and Wi-Fi before any upload. Leave the device awake after reopening to allow another check. |
| Conflicting changes | A choice is required. The client protects a later server position even when a local upload is requested. Pending sessions stay local until the conflict clears. |

When BookOrbit sends a range within one chapter, PBookOrbit checks both
ends against the EPUB. It resumes at the start, using the first nonblank
text in the range if the start is an element. A device upload must advance
past the end of the range and increase the server percentage.

On wake, the background worker requests a silent Wi-Fi connection if an
EPUB reader is open or a reading session is queued. This also applies
before the reader regains focus. If the connection fails, the worker
keeps pending changes and waits for connectivity or another wake.

The position identifies a text fragment in the EPUB. Font size and layout
can change the page on which it appears. Percentages are estimates. A
session's change is measured between its two local positions and can differ
from the change between two BookOrbit readings. BookOrbit labels these
sessions as web. A jump on its own should never create a session.

## Troubleshooting and removal

Use **Check now** on the progress page. Check the edition and the active
PocketBook profile before replacing any file. Keep a backup of local books
and notes. If startup reports a modified file, inspect the existing
association and backup before making changes. PBookOrbit preserves
unrecognised changes. The device-wide switch controls the EPUB entry in
`system/config/extensions.cfg`. Its backup is in `system/config/.pbo-epub`.
Keep these files together. Open the app after an update to refresh its
managed starter. A modified starter requires manual review.

For diagnostics, check `pbookorbit-sync.log` and `pbo-epub-start.log` at
the root of device storage. The former can be disabled under **Sync log**.
If a server position fails verification, `server-cfi` records the failed
check without the position itself. For example, `element-id` means
an ID differs at the given path, `text-node` means the path has no text
and `offset` means the character position is invalid.
Treat logs as private. Redact identifiers and times before sharing.

Disabling either account switch discards queued reading sessions. Let
wanted uploads finish first. Disable **Start with EPUBs** and verify that
the original association has been restored before removing the starter
or uninstalling PBookOrbit.

## Design and verification

- [Match files and protect progress](adr/014-native-epub-progress.md)
- [Keep the native reader in charge](adr/015-epub-launch-and-wake.md)
- [Publish verified reading sessions](adr/016-reading-sessions.md)
- [Device observations and limitations](READER_FINDINGS.md)
- [BookOrbit requests](BOOKORBIT_API.md#file-reading-progress) and [local state](LOCAL_DATA.md#native-reader-sync)
- [Regression tests](TESTS.md#native-reader-sync)
