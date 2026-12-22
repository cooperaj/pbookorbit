# PBookOrbit

PBookOrbit lets you use your [BookOrbit](https://github.com/bookorbit/bookorbit) library
from a PocketBook. You can browse it, download books and audiobooks, and read or listen
to them with the PocketBook's own reader and audiobook player. It's designed to look like
one of the device's built-in apps rather than a port of something else.

## Features

- Sign in with the same server, username and password you use on the BookOrbit website.
  Your password isn't stored, and the device appears in your account's session list as
  "PocketBook <model>".
- The library is laid out like the PocketBook's own library app, with covers, authors and
  series. You can filter to ebooks or audiobooks, sort it a few ways, jump to a letter
  with the A-Z rail and page through with the page keys.
- Tabs for collections, series and authors, with series and authors filtered to ebooks,
  audiobooks or downloaded books like the library. While online you can make collections,
  and hold one of yours to rename or delete it. A book's menu adds it to a collection, or
  takes it out of the one you're looking at.
- Mark favourite books from their menu or the heart on Book info. BookOrbit has no
  favourites of its own, so they're kept there in a private Favorites collection. Ones you
  mark or unmark offline are sent the next time the app is open and online.
- If your server has several libraries, each view's filter menu chooses which one it
  shows. The library shows one at a time; the other views can show every library too.
  The library, Series and Authors keep their choice for next time.
- Ebooks, audiobooks and downloaded only are the same in every view, and kept for next
  time. A search starts with them, and changing them there changes only that search.
- Pages for each book and author, with links through to everything else by that author
  or in that series. Editions linked in BookOrbit (another library's copy, an audiobook
  with another narrator) show once in the lists, and a book's page names the edition
  shown and opens a list of them all, which can be narrowed to one library.
- Search that updates as you type, and remembers recent searches. Results can be narrowed
  to one library, ebooks, audiobooks or downloaded books, and sorted like the library.
- Ebooks download to `Books` and open in the reader. Audiobooks go to `Audio Books` and
  play in the Audiobooks app. An audiobook in several files (one per track) downloads
  whole, into a folder of its own. If a book's editions include both, the download
  offers either.
- It can find books you already had on the device (from KOReader's BookOrbit plugin, for
  example) and mark them as downloaded.
- [Sync EPUB positions with BookOrbit](docs/READER_SYNC.md) in both directions
  using the native reader on the InkPad Color 3 (U743k3.6.10.2854).
  Enable reading time separately in **Reading progress**.
- Works with night mode, and uses your BookOrbit accent colour.
- Follows the system's text size, bold text, grey text contrast and OpenDyslexic font.
- Adds its own tile to the applications screen, and shows up properly in the task
  manager.

## Screenshots

| | |
|:---:|:---:|
| ![Sign-in page](docs/images/login.png) | ![Library](docs/images/library.png) |
| Signing in | The library |
| ![Book info page](docs/images/book-info.png) | ![Series tab](docs/images/series.png) |
| A book's info page | Series |
| ![Authors tab](docs/images/authors.png) | ![Author info page](docs/images/author-info.png) |
| Authors | An author's page |

## Installation

The app has been tested on an Era Color and an InkPad Color 3 running firmware 6.10.
Contributors' builds have also run on an InkPad 4 (B288, firmware 6.10) and an InkPad
One (PB1030) with firmware 6.11.
It needs firmware 6.10 or newer, as older firmware doesn't have the Qt 6 libraries the app
uses. Builds are for firmware 6.10, 6.11 on B288 devices, and 6.11 and 6.12 on RK3566
devices. Your BookOrbit account will need permission to download books.

1. Download the zip for your device from a release: `RK3566` for the InkPad One, Verta and
   Verta Color (the one for your firmware, 6.11 or 6.12), `B300` for the Era Color,
   InkPad Color 2 and InkPad Color 3, `B288` for the others (6.10 or 6.11, as your firmware).
   Or build it yourself (see below).
2. Plug the PocketBook into your computer and unzip it into the device's `applications`
   folder. That gives `applications/pbookorbit.app` and `applications/pbookorbit/`.
3. Eject it, go to Applications and open `pbookorbit`.
4. On first run it adds a PBookOrbit tile to the applications screen. The tile won't show
   up until the device restarts, so it'll offer to do that for you.
5. Sign in with your server address (`books.example.com`, say), username and password.
   It uses https unless you type `http://` in front.

### Reading progress

On a supported device, open **Reading progress** from the menu and turn on
**Sync this account**. Open an EPUB downloaded from BookOrbit. For a copy already
on the device, select it on the progress page to verify that the files match.

- Turn on **Sync reading time** to send sessions with confirmed forward progress.
- Turn on **Start with EPUBs** and restart the device to start PBookOrbit when
  you open an EPUB from the PocketBook library. This setting applies to all accounts.

See [setup and troubleshooting](docs/READER_SYNC.md) for offline behaviour,
position conflicts and how to restore the original EPUB association.

![Reading progress in the emulator](docs/images/reading-progress.png)

### Updates and removal

To update, choose Check for updates in the menu. It looks for a newer release on GitHub,
and can download and install it and restart the app. Or unzip a new release over the old
one.

Before uninstalling, let any pending sessions finish and turn off **Start with EPUBs**.
Check that the original reader association is restored before removing
`system/bin/pbo-epub.app`.

To uninstall, delete `applications/pbookorbit.app`, the `applications/pbookorbit` folder,
`pbookorbit-launcher.log` and `pbookorbit.log`, and the two icons in
`applications/icons` (`pbookorbit.bmp` and `pbookorbit_f.bmp`). You can remove the tile
from the device itself. Before adding the tile the app saved the original launcher config
as `system/config/desktop/view.json.before-pbookorbit`, so you can also rename that back to
`view.json`. The app keeps its data in `system/config/pbookorbit.db` and its cached covers
in `system/cache/pbookorbit-covers`, and both can be deleted.

## Development

It's a Qt 6/QML app built on the PocketBook SDK. Builds go through
[pocketbook-kit](kit), which runs the SDK inside a container, so all you need on your
machine is `git`, `make` and podman or docker.

```sh
git clone --recurse-submodules <this repo> pbookorbit
cd pbookorbit
make setup    # first time only: builds the container image and downloads the SDK
make run      # build and run in the emulator
make run-offline   # the same, with no network
make fake-server   # a fake BookOrbit server, then in another terminal:
make run-fake      # the app signed in to it
make arm      # build for the device, into build/pbookorbit/<sdk>/arm/pbookorbit.app
```

The kit lives in `kit/` as a submodule. See its README for picking an SDK (use
`kit/pb.sh use B300-6.10` for the Era Color and other B300 devices), making the emulator
match your device, and driving the app headless with `kit/pb.sh drive . <script>`.

`make test` runs the full suite. For a shorter run, use `make test SUITE=fast` or choose
[a test suite](docs/TESTS.md).

Set `PBOOKORBIT_DB=<file>` to point the app at a
different database, which keeps tests away from your own sign-in; for `make run`, pass it
through the kit as `PB_ENV="PBOOKORBIT_DB=<file>"`.

`make release` builds a release's files, a zip per SDK in `build/release`, named
`pbookorbit-<version>-<sdk>.zip` from `git describe`. Tag the commit first (e.g. `0.10.0`
or `0.10.0-beta`) and attach the zips to a GitHub release of that tag, as Check for updates
looks for them there. If you're handing the app to people who all use the same server, you
can build it with the server already filled in. They can still change it.

```sh
make release SERVER=books.example.com
```

The app shows its text in the system's language: the words the system's own apps use come
from the firmware's language files, and the rest from translations in `src/i18n`, which
`make translations` updates from the source. See
[docs/LANGUAGES.md](docs/LANGUAGES.md), and [src/i18n/TRANSLATIONS.md](src/i18n/TRANSLATIONS.md) to
translate the app.

The icons are SVGs in `src/icons`. Run `make icons` after editing them to regenerate the
BMPs (you'll need `rsvg-convert` and ImageMagick).

There's more detail on how it works, including the BookOrbit API calls it makes, in
[docs/](docs/README.md). [NOTES.md](NOTES.md) is a collection of things learned about the
PocketBook firmware and SDK, and [TODO.md](TODO.md) is the to-do list.

[AGENTS.md](AGENTS.md) has the rules for working on the code, for people and coding agents
alike. If you use Claude Code, add a `CLAUDE.md` at the root with the line `@AGENTS.md`.
Git ignores it.

## Diagnostics

The app writes `pbookorbit.log` to the root of the device's storage. It's cleared every
time the app starts, and normally only has startup information and errors in it.

To get a fuller log, tap the title at the top of the screen six times. That turns on
diagnostics logging, which records requests and timings, Wi-Fi connections, screen
updates, and memory use every 10 seconds. It stays on until you tap six times again.
If you're reporting a bug, turn it on, make the problem happen, then plug in the device
and attach the log.

When running in the emulator, the log is in `build/pbookorbit/<sdk>/pc/system/mnt/ext1`.
