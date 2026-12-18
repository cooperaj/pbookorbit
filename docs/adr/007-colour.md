# ADR-007 Adapt cover art and the BookOrbit accent to colour e-ink

**Status** Accepted

## Context

Plain thumbnails looked washed out beside the Era Color's library. In the
recorded comparison, InkView's default adjustment on RGB pixels gave the
closest match across all three samples. Dithering depends on the output size.

## Decision

Pass 24-bit RGB rows to `adjustAreaDefault()` at display size. Cache the
adjusted covers as PNG. For a solid accent, adjust a 16 × 16 patch and
average the pixels.

Read the last saved accent from `/user-preferences/theme`, with teal as the
fallback. The format badges can use this highlight even if the user has
since disabled theme sync. Clear the cached choice on sign-out.

## Consequences

A cover at another size needs its own rendering. The emulator barely changes
the pixels, so visual comparisons require a colour device. The accent can
differ from an unsynced browser preference.

## Evidence

[Device measurements](../../NOTES.md#colours-on-the-colour-e-ink-screen) ·
[Accent observations](../../NOTES.md#the-users-accent-colour) ·
[Pixel conversion](../../src/ui/einkcolors.cpp) · [Theme](../../src/ui/theme.cpp) ·
[Cover cache](../LOCAL_DATA.md#covers-and-photos)
