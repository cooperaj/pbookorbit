# ADR-010 Use a native BookOrbit session per device

**Status** Accepted

## Context

Readers need to resume a session after a restart and continue using local
books when Wi-Fi sleeps. BookOrbit can identify each device independently
in the user's session list.

## Decision

Route BookOrbit requests through `Session`. Sign in with the user's server
credentials, using HTTPS by default. Keep the access token in memory and
persist the rotating refresh token in the app database. Discard the password.
Preserve the session if refresh fails because the server is unreachable.

## Consequences

Sign-out can end this device's session independently. A real database contains
a credential. Use an isolated `PBOOKORBIT_DB` for development and synthetic
data for fixtures. A transport failure and a rejected session require
different handling.

## Evidence

[Sign-in](../SIGNING_IN_AND_OFFLINE.md#signing-in) · [Session](../../src/core/session.h) ·
[Session tests](../../tests/qml/app/tst_session.qml) ·
[Development setup](../../README.md#development)
