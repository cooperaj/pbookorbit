# Diagnostics

## Diagnostics log

`pbookorbit.log` is written to the root of the device's storage
(`build/pbookorbit/<sdk>/pc/system/mnt/ext1` in the emulator). It's cleared on each start,
except when the launcher starts the app again after an update, which adds to it.

- `diagnostics::log()` always writes, for errors and startup information.
- `diagnostics::trace()` only writes while diagnostics logging is on (tap the title six
  times).

With logging on, the log records:

- each request, with its status and timing
- Wi-Fi connections, and changes in the network state (`QueryNetwork()`, checked every 2
  seconds)
- the book list switching A2 on and off while scrolling, and updates asked to be HQ or
  fast (see `src/ui/eink.h`)
- every 10 seconds, the frames rendered, memory use (`VmRSS`), thread count and network
  state

## Logging screen updates

The firmware can log each update the platform plugin and inkview make, with its region,
type and any wait for the panel. Logging slows updates a little.

To turn it on, create `/tmp/p7` writable by the app, which doesn't run as root:
`mkdir /tmp/p7 && chmod 777 /tmp/p7`. It's cleared on restart. Then put this line in
`system/config/logger.cfg` on the device's storage, and start the app:

```
pbookorbit=/P7.Sink=FileTxt /P7.Pool=2048 /P7.Trc.Verb=0 /P7.Format="%lv {%tf} %ti [%fs:%fl] %mn %ms" /P7.Dir=/tmp/p7/ /P7.Roll=4mb /P7.Files=8
```

Delete the file to turn it off.

## Native EPUB sync

The [reading progress page](READER_SYNC.md) controls `pbookorbit-sync.log`.
The separate `pbo-epub-start.log` records the most recent handler step.
Use both files to distinguish opening, wake comparison, choice, task change
and deferred upload. The sync log includes timestamps and book and file IDs.
Remove personal data before sharing. Look for
`wake-check=start` and either `wake-check=complete` or
`wake-check=cancelled`. After choosing BookOrbit, `open=foreground`
identifies the active book and `wake-baseline=accepted` records acceptance
of the target. A later `jump-baseline=active` means the previous device
value is still being reported. See [device findings](READER_FINDINGS.md).
