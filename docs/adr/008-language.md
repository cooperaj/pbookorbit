# ADR-008 Combine PocketBook labels with bundled translations

**Status** Accepted

## Context

PocketBook already translates common controls. Its language files can
omit a key, return an empty value or use a language code that Qt interprets
differently. BookOrbit-specific text also needs translations and plurals.

## Decision

Read the firmware language at startup and map it to a Qt locale. Mark an
exact system equivalent with a disambiguation key such as
`qsTr("Cancel", "@Cancel")`. Prefer the app's translation, then a non-empty
firmware translation distinct from the key. Fall back to the English
catalogue and ultimately the source string.

## Consequences

A translator can override a firmware label. Missing entries remain readable.
A language change takes effect on the next launch. New text must be marked
for translation and included when running `make translations`.

## Evidence

[Firmware languages](../../NOTES.md#languages) ·
[Translator](../../src/core/translator.cpp) ·
[Translation guide](../../src/i18n/TRANSLATIONS.md)
