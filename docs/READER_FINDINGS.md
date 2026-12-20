# What the native reader tests established

[Current setup](READER_SYNC.md) · [Regression tests](TESTS.md#native-reader-sync)

## InkPad Color 3, U743k3.6.10.2854

| Observation | Consequence |
| --- | --- |
| The reported chapter counters matched spine entries. A stored CFI for marker 1514 in the synthetic EPUB preceded different visible pages. | Compare resolved text locations. A constant page correction is unsafe. |
| The native reader sometimes saved only after focus loss. A timer sometimes stopped during sleep. | Record active intervals separately and re-read on return. Cover closure cannot guarantee an immediate upload. |
| Web CFIs included element IDs that a numeric-only parser rejected. | Resolve assertions against the verified EPUB before passing numeric positions to the native reader. |
| The library may reuse a per-book association. The native reader can remain open when a window loses focus. | Check the actual handler, task and book association. Return focus before attempting a controlled close. |
| A reader already showing the book could ignore a new target. A launch that returned zero could show the correct page several seconds later. | Verify closure, reopen once and check for the matching foreground book. Remember the target while the firmware reports the old position. |

On a numbered synthetic EPUB, a chapter heading and its first visible
paragraph shared a display label but had distinct CFIs. The heading could
be absent from the saved text position. On a regular EPUB, web and native
positions with different markup could resolve to the same text. Validate
each ID against the actual edition before normalising it.

During one wake, the EPUB starter received an explicit position even
though the call returned 0. The expected task appeared about four
seconds later. Treating the return code alone as a failure caused a
duplicate conflict prompt. The client now waits up to 60 checks at
150 ms intervals for both the book task and subtask to be active.

In the end-to-end device test, the user saw the check on wake,
selected BookOrbit and reached the expected text without a second prompt.
Server position and session count stayed unchanged during the jump.
After further reading, two checks while the cover was closed still showed
the earlier values. After the reported book closure, a newer position
and a single additional session had matching endpoints. The exact upload
trigger was not observable from the server.

## What the labs establish

The SDK tests use controlled reader snapshots, a local HTTP server and a
temporary client database. Dedicated Docker experiments verified the
native BookOrbit request and readback paths. The offline ARM environment
can run firmware code against simulated tasks and a virtual framebuffer.
Both grayscale and colour source pages matched
the copied pixels. The ARM tests cover cancellation,
delayed foreground tasks and timeouts. Neither a return code nor these
tests verify physical E-Ink output or real sleep behaviour.

## Open checks

- The recorded session delta was 1.19 percentage points while consecutive
  server positions differed by about 0.23. Compare the locally resolved
  session endpoints with web percentages before changing the estimator.
- Test cancellation on hardware and a second wake without a web change.
  Confirm the actual return code in a redacted device log.
- Recheck file association, task handling and the system library schema
  before enabling another firmware. Check other EPUB structures against
  the native reader before expanding supported CFI forms.
