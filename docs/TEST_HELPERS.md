# Test helpers

How the tests get their stand-ins for the app, the server and the device. Running, laying
out and writing tests is in [TESTS.md](TESTS.md).

## The test app

`tests/qml/main.cpp` sets up the globals the QML expects, as the app's `main.cpp` does,
with the app's real objects and image providers. It adds three of its own:

- `fakeServer`, the stand-in BookOrbit server on 127.0.0.1
- `inkview`, the fake inkview (see [inkview in tests](#inkview-in-tests))
- `keyboard`, the on-screen keyboard. `FakeKeyboard` takes the place of the offscreen
  platform's input context, which has none, so tapping a text field brings it up over the
  bottom of the window, as on the device, and `Qt.inputMethod` reports it.
  `keyboard.visible` and `keyboard.rect` say whether it's up and where.

`testApp.reset(settings, options)` replaces the app's objects with new ones on a new
database, in a new temporary folder that is also the working directory. `settings` go in
the database first, as though the app had been used before: `{serverUrl, username}` is a
signed-out user, and a `refreshToken` as well makes a saved session.

## The fake server

A test typically opens the app or a page, says what the server replies with, taps and
types, then waits for the result with `tryCompare` or `tryVerify`. `fakeServer` has:

| Call | Does |
|---|---|
| `respond(method, path, status, fixture, match)` | Replies with a fixture from `tests/fixtures/` |
| `respondJson(method, path, status, body, match)` | Replies with a body made in the test, such as a list of 60 series |
| `requests` | What the client sent |
| `requestsTo(method, path)` | Those sent to one method and path, such as `requestsTo("GET", "/api/v1/books/1")` |
| `reachable = false` | Refuses connections, as when the network is down |
| `hold(method, path)`, `release(method, path)` | Keeps those requests waiting until released, for acting while a reply is on its way |

With `match`, a reply is only for requests whose body has those fields, such as `{sort:
[{field: "author"}]}`, so one path can answer each sort or filter with its own fixture.
Objects and arrays in it need only be part of the body's, and the latest reply that
matches wins.

## UiTestCase

`UiTestCase` finds and uses items on screen. `under` is optional in each, and limits the
search to under that item instead of `root`.

| Function | Does |
|---|---|
| `find(name, under)` | The item with that `objectName` |
| `tap(name, under)` | Taps it |
| `type(name, text)` | Taps a field and types into it |
| `tapText(text, under)` | Taps the one visible place a text shows, such as a dialog's "Download" |
| `expectText(text, under)`, `expectNoText(text, under)` | Wait for a text to show or go. A `RegExp` matches text that changes, such as `/^Downloading /` |
| `signIn(server, username, password)` | Fills in and sends the sign-in form |
| `textSettings(scale, bold, contrast)` | Sets the system's text settings (see [ACCESSIBILITY.md](ACCESSIBILITY.md)) |

## AppTestCase

`AppTestCase` adds `open(settings, options)`, which resets `testApp`, opens `main.qml` as
`root` in a window of its own and, once it's drawn, calls `bookOrbit.start()` as
`main.cpp` does. The options are:

| Option | Does |
|---|---|
| `offline: true` | Starts with no network, as `PBOOKORBIT_OFFLINE=1` does. `testApp.offline` turns it on or off while the app is open |
| `books` | Entries saved in the database first. A book with a `file`, such as `"dune.epub"`, is downloaded: the file is made in `Books`, or `Audio Books` for an audiobook |
| `files` | Book files in those folders that the app hasn't recorded, for Find books |
| `apps` | The system's apps for each format, for Open with: `{epub: [{app: "koreader.app", name: "KOReader"}]}` |
| `nightMode: true` | Starts with the system in night mode |
| `firmware` | The version `GetSoftwareVersion()` gives, such as `"U700k3.6.10.2359"`; none by default |
| `opened` | When the system's reader last opened files in `Books`, or its player last played files in `Audio Books`, by name: `{"dune.epub": "2026-11-14T10:00:00Z"}`. Made into the system's library and audiobook databases |

It also has helpers for common steps:

| Helper | Does |
|---|---|
| `savedSession` | Settings for a signed-in user of `fakeServer` |
| `serveLibrary(books, jumpBuckets)` | Has the server answer for the library with those fixtures (three books by default) |
| `openLibrary(books, jumpBuckets, options)` | Both, and opens the app on the library |
| `openLinkedLibrary(options)` | Opens the app signed in, with the server answering for the books with linked editions in `tests/fixtures/editions` (`fakeServer.respondFrom("editions/routes.json")`) |
| `duneEdition(id)`, `onDevice(book, file, extra)` | An edition of Dune in those fixtures as a book entry; a book entry for the `books` option with its file on the device |
| `openSeries(name)` | Opens a series' books from the Series tab |
| `bookRow(title, listName)`, `titlesIn(list)` | Find a book's row; read a list's titles |
| `holdBook(title)` | Opens a row's menu without the second-long hold (`tst_bookmenu` holds for real once) |
| `groupRows(pageName)` | Reads a Collections, Series or Authors list as `"Dune (3), ..."` |
| `groupRow(pageName, name)`, `sortBy(pageName, option)` | Find a group's row; pick a sort |
| `lookedUp(field)` | The series or authors whose books have been asked for |
| `expectOnDevice(title, formats)`, `expectNotOnDevice(title)` | Wait for a row to mark those formats (`"epub, m4b"`) as on the device, or none |
| `expectOpenedInReader(file, app)`, `expectOpenedInPlayer(file)` | Wait for the app to ask the system to open that file, and nothing else |

## inkview in tests

The tests never call `InitInkview()`, so the inkview calls that would reach the device are
faked. `tests/support/fakeinkview.cpp` defines them. A function defined in the test
program takes the place of a shared library's, so the app's code calls these instead of
libinkview's. They're compiled against the SDK's `inkview.h`, so a fake whose signature
drifts from the real one won't build.

| Faked | How |
|---|---|
| Opening books and apps (`OpenBook()`, `OpenTask()`, `SetFileHandler()`) | Recorded as `inkview.openedBooks` (`[{path, app}]`) and `inkview.openedTasks` (`[{app, args}]`). Nothing opens |
| The library scan after a download or delete (`SendEventTo()`) | Counted as `inkview.libraryScans` |
| The system's apps for each format (`GetSupportedFileTypes()`, `GetLangText()`) | From the `apps` option. Other system keys have no text, so the app's text is in English |
| Theme icons (`GetResource()`) | A white 32x32 bitmap for every name, about a theme icon's size, so the real `ThemeImageProvider` works and buttons sized by their icon can be tapped |
| Night mode (`IvGetScreenModeInversion()` and the app capabilities) | From the `nightMode` option |
| Text settings (`iv_text_scale_percentage()`, `iv_text_bold_enabled()`, `iv_text_contrast_enabled()`) | Set with `textSettings()`; a test that sets them puts them back with `textSettings(100)` in its `cleanup()` |
| The firmware version (`GetSoftwareVersion()`) | From the `firmware` option |
| The device model and the task manager (`GetDeviceModel()`, `GetCurrentTask()`, `GetTaskInfo()`, `SetTaskParameters()`, `SetSubtaskInfo()`) | Fixed answers |
| `QueryNetwork()` | Connected unless `testApp.offline` |

Every other inkview call is the real one. Pure ones such as `adjustAreaDefault()` and
`NewBitmap8()` work without `InitInkview()`; anything that talks to the system needs a
fake added.

The client's network calls are left out of the PC build anyway, so `PBOOKORBIT_OFFLINE` is
what turns its network off. On the PC build, inkview's storage paths (`FLASHDIR`,
`CONFIGPATH`) are relative to the working directory, which is why `testApp` runs in a
temporary folder. The client's log has no folder there, so it goes to the test output.
