# Updates

"Check for updates" in the header menu, signed in or out, asks GitHub for the app's
releases (`api.github.com/repos/cooperaj/pbookorbit/releases`, one request, connecting
Wi-Fi first) and says whether there's a newer one. Changelog opens the release's GitHub
page in the browser.

Update downloads the release's zip and checks it against the SHA-256 GitHub lists for it.
It unpacks it with `src/core/zipreader.h` (zlib, since Qt's zip reader is private API):
the new launcher straight over `applications/pbookorbit.app`, and the binary into
`pbookorbit/update/`. Restart now quits and has the launcher start the new version; Later
leaves it for the next start. See `src/core/updater.h`.

**Versions** are the build's `git describe` (the kit's `PB_APP_VERSION`), compared as
semantic versions with release tags such as `0.9.0-beta`. A build made after a tag counts
as that tag. Drafts are ignored, and pre-releases count until the app is 1.0.

**Release files** are `pbookorbit-<version>-<sdk>.zip`, one per SDK, such as
`pbookorbit-1.0.0-B300-6.10.zip`, made by `make release`. The app takes the file for its
own build's chip (B300, from the kit's `PB_SDK`) with the newest firmware no newer than the
device's. So a B288 device that moves to 6.11 firmware also moves to the B288-6.11 build,
and B300 devices on 6.11 keep taking the 6.10 build until there's a B300-6.11 one. A newer
release with no file
for the device is reported as not ready for it.

## The launcher

The app runs from `applications/pbookorbit/pbookorbit`, started by
`applications/pbookorbit.app`. That's a shell script (`src/launcher.sh`) modelled on
KOReader's launcher. After the app exits, the script:

- installs a binary left at `pbookorbit/update/pbookorbit`, keeping the old one as
  `pbookorbit.old`
- puts the old binary back if the new one fails within 30 seconds of starting, and
  otherwise deletes it once the new one has run
- starts the app again if it left a `pbookorbit/restart` file

Before starting the app it sets `GLIBC_TUNABLES` for firmware 6.11's executable-stack check
and `LC_ALL`. On hard-float devices (the RK3566 ones) it also points the library and Qt plugin
paths at the firmware's own in `/ebrmain` (see Rockchip RK3566 in NOTES.md).

It logs to `pbookorbit-launcher.log`, with the app's output. It passes its own path in
`PBOOKORBIT_LAUNCHER`, so the home screen tile starts the script rather than the binary.
