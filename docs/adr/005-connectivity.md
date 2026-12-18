# ADR-005 Check for Wi-Fi recovery on user input

**Status** Accepted

## Context

The Era Color running 6.10 delivered no Wi-Fi connection events to the app.
The radio can also go idle while the server is available. Polling consumes
battery and a silent reconnect can block for several seconds.

## Decision

While offline on the device, `Session` samples `QueryNetwork()` on touch,
mouse press or key press at most once every three seconds. A newly observed
connection triggers a server check. When a request needs a silent Wi-Fi
reconnect, run `NetConnectSilent` on a worker thread.

## Consequences

The interface stays responsive while the radio wakes. Wi-Fi readiness
alone cannot establish server reachability. Automatic detection through
this input path can wait until the next interaction.

## Evidence

- [Wi-Fi observations and timings](../../NOTES.md#wi-fi)
- [Session event filter and reconnect handling](../../src/core/session.cpp)
