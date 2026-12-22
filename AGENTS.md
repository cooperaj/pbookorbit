# Working on PBookOrbit

These rules are for all persons and coding agents that change this repository.

Other documents give more information:

- [README.md](README.md) tells you how to build the app.
- [docs/](docs/README.md) tells you how the app works.
- [NOTES.md](NOTES.md) contains information about the firmware and the SDK.
- [TODO.md](TODO.md) is the list of work to do.

Before you change an area of the app, read the applicable document. Before you do research
on the device, read NOTES.md. The answer is possibly there.

## Build and run

- Use the Makefile for all builds. The Makefile uses the kit in `kit/`, which is a git
  submodule. The targets are `setup`, `run`, `run-offline`, `fake-server`, `run-fake`,
  `arm`, `test`, `drive`, `translations` and `icons`.
- The kit runs the SDK in a podman or docker container.
- The kit gets the SDKs and the emulator system folder only from the file `sdks.conf` in
  `PB_HOME`. Do not put SDK or firmware download URLs in this repository or in the kit.
- If you use `timeout` with `make test` or `kit/pb.sh`, or if you stop them, the container
  does not stop. After this, use `podman ps` (or `docker ps`) to find the containers that
  continue to run. Stop them.

## Agents and their users

- Do not commit or push. The person that you work for does this.
- When you complete a step, give a summary and a possible commit message. Then stop and
  let the person examine the work.
- An instruction to commit applies only to the change that it is about.
- The person must write the description of a pull request. Do not write it for them. The
  person must understand the work of their agent and be able to explain it. Pull requests
  that do not have a description from a person may not be accepted.
- Stop and speak to the person before you make a workaround in these conditions:
  - The BookOrbit API does not directly support the function.
  - The change starts to spread to many files that you did not expect.
- When you stop, tell the person about the problem, the cost of the workaround and the
  alternatives. Alternatives include a smaller scope, a different user interface or a
  change to the BookOrbit API.
- Do not say how the device operates if nobody saw it on a device.
- If a test finds a bug, it is "found in tests" only. To confirm the bug, show it in the
  emulator with the old code. Then show the fix in the emulator.

## Scope and design

### The BookOrbit API

- PBookOrbit uses the BookOrbit web API only.
- To sign in, the app sends `POST /auth/login` with `clientKind "native"`. The server
  gives a Bearer token and a refresh token. The refresh token changes each time that the
  app uses it.
- Do not use the `/koreader/` endpoints. Do not use KOReader sync credentials.
- The BookOrbit API has no documentation. To find endpoints, read `server/src/modules/`
  and `client/src` in the `bookorbit/bookorbit` repository.
- Write each new endpoint in [docs/BOOKORBIT_API.md](docs/BOOKORBIT_API.md).

### The user interface

- The app must look like an app that is part of the PocketBook firmware.
- Use the sizes in `src/qml/units.js`. These sizes come from the Qt controls of the
  firmware.
- Measure from device screenshots only for native apps that do not use Qt. Divide the
  pixels by the dp scale of the device. Use dp values that are whole numbers.
- Write headings, buttons and calls to action in capital letters. Write menu items, links,
  labels and content as usual.
- Use the theme icons of the device.
- Do not use the "↓" character as a menu arrow. Use the `arrow_down` theme icon.

### Device resources

The device has little memory and a slow processor.

- Do not make lists, fill models or get images for views that are not visible.
- A hidden `ListView` with a model that is not empty makes delegates. Do not let this
  occur.
- Do not send the same request two times. Use the diagnostics log to find duplicate
  requests.

### Offline mode

- When the user is signed in, the app shows offline mode with downloaded books in two
  conditions: there is no network, or the server does not reply. The app does not show a
  difference between these two conditions.
- Only the sign-in page shows the difference between no network and no server reply.
- Do not add a different state for "server down".

### Libraries and filters

- Each view has its own library selection.
- The content type and "Downloaded only" filters apply to all views.
- Do not make one library selection for all views.
- Do not let the user select more than one library but fewer than all. The API accepts
  only one `libraryId`.
- For more information, read the feature list in the README and
  [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

### Firmware databases

The app can read the databases of the firmware, for example `explorer-3.db`, the system
library.

- Never write to a firmware database.
- Open the database in read-only mode.
- Use each schema only on the firmware versions where somebody examined it. On other
  versions, do not use the function.
- The app must operate fully without these databases.

### No migration code

These rules apply only during the initial beta. After the first stable release (version
1.0), changes to stored data must include migration code.

- Do not write migration code or code for backward compatibility.
- Do not read old settings keys, old cache names or old formats.
- Do not write comments about earlier versions.
- When a change makes stored data unusable, tell the person which data is unusable.
  Delete that data from your test device and from your emulator.

### Shared code

- Before you write a helper, a component or a C++ function, look for one that does
  almost the same thing. Change that one so that it does both things.
- If new work makes a copy of existing behaviour, make a shared version as part of that
  work.
- This rule also applies to rules that are in QML and in C++, for example lists of
  formats.
- Code that only looks the same can stay separate.

## Code style

- Write short, simple comments, as a person writes them.
- Do not write sentences that use many colons. Do not write lists with bold labels.
- Write sizes as `Units.dp(...)` values. Do not add comments that give device pixels.
  Pixel values that are facts are permitted, for example a line of 1 pixel that is not
  scaled.
- Put a blank line between the steps of a function.
- Put SQL and similar blocks in named constants.
- Use RAII (`std::unique_ptr` with a deleter) for C handles.
- Do not use "I" in documents or in the README.

### Icons

- Icons are image files. Do not draw icons in code.
- The SVG source files are in `src/icons`. Use `make icons` to make the BMP files from
  them.

### Text and languages

- If the firmware has a system string with the same meaning, use
  `qsTr("English", "@Key")`. Select the key by its context, not only by its English text.
- For other text, use `qsTr()`.
- After you change text, use `make translations`.
- For more information, read [docs/LANGUAGES.md](docs/LANGUAGES.md).

### The launcher script

`src/launcher.sh` runs in the BusyBox `sh` of the device. This shell cannot do
arithmetic with `$((...))`.

- Use `expr` for arithmetic.
- Use only simple POSIX sh.
- Use shellcheck on the script.
- Test each change on a device. If the script has a syntax error, the app does not start
  and cannot update itself.

## Firmware and SDK research

- Never commit PocketBook system binaries or copies of them.
- Never commit code that copies system binaries from the device.
- Do this type of research outside the repository. Write only the results, as text, in
  NOTES.md.
- You can copy theme images, configuration and fonts for the emulator. The
  `device-export` tool of the kit does this.
- Do not put private data in the repository or in its history. Private data includes
  server addresses, user names, passwords, tokens and vendor download URLs.

## Tests

`make test` runs the C++ tests and the QML tests without a display. The rules for tests
are in [docs/TESTS.md](docs/TESTS.md). The test helpers are in
[docs/TEST_HELPERS.md](docs/TEST_HELPERS.md).

- An app test follows the steps of a user from the start to a result, for example
  `test_aUserCanDownloadABookAndReadIt`.
- Use one test file for each goal of the user.
- The steps between the start and the result are part of the test. Do not write
  separate tests for them.
- Test shared behaviour one time only:
  - Test a shared component in `tests/qml/components/`.
  - Test shared client code through one view.
  - In the file of each view, test only the parts that are special to that view.
- When a test selects one option from many, do not select the first option. This makes
  sure that the order of the options cannot make the test pass.
- If you add an inkview call that goes to the system, add a fake for it in
  `tests/support/fakeinkview.cpp`.
- The tests use a dp scale of 1. Thus they do not find problems that occur only at the
  scale of the device or in the stacking order.
- For a visual change that must not change the screen, take screenshots with
  `kit/pb.sh drive` from the old code and from the new code. Compare the screenshots.

## The emulator

- Do not use your own sign-in for tests. Start the app with
  `PBOOKORBIT_DB=<scratch>/test.db`. For `make run`, use `PB_ENV="PBOOKORBIT_DB=..."`.
- Do not write, replace or delete the emulator's own `pbookorbit.db`.
- After the test, sign out of the test session.
- To control the emulator automatically, use `kit/pb.sh drive . <script>`. Never use
  xdotool on the display of a person.
- `pb drive` uses the same folder as the emulator.
  - Do not delete the cover cache from a drive script.
  - Each start of the app replaces `pbookorbit.log`. QML warnings go to this log, not to
    stdout.
- Run only one emulator at a time. If two emulators use the same database, they change
  the refresh token and each emulator signs the other out.
- Before somebody examines a change to the app, run it in the emulator. Take screenshots
  of the changed screens before and after the change.
- To use the app without a BookOrbit server, run `make fake-server` in one terminal and
  `make run-fake` in a different terminal. The app signs in to the fake server
  automatically. For more information, read [docs/TESTS.md](docs/TESTS.md).
  - The fake server gives only the responses in its routes file. Other requests get
    404.
  - When you need data that the BookOrbit server of the person does not have, add
    routes and fixtures for that data only. Do not make a full copy of the BookOrbit
    API in the fake server.
- The emulator cannot show these items:
  - E-ink waveforms
  - Real touch gestures
  - Wi-Fi
  - The real keyboard
  - Books that open in the reader.
- For these items, use a device.
- If a bug occurs only on the device, read the `pbookorbit.log` and the settings of the
  device before you make a theory.
