# Working on PBookOrbit

PBookOrbit is a PocketBook client for BookOrbit. It uses C++17, Qt 6 Quick/QML,
InkView and SQLite. The system reader and player open the downloaded files.

Start with the [developer overview](docs/README.md) for setup and a map from features
to tests. See [architecture](docs/ARCHITECTURE.md) and the [BookOrbit API](docs/BOOKORBIT_API.md)
for design and request details.
Check [NOTES.md](NOTES.md) for firmware observations and [TODO.md](TODO.md) for open
questions before assuming a device or server feature works.

## Agent workflow

Main coordinates the work and communicates with the user. Only Main spawns
agents. Main defines scope, assigns separate files to parallel writers,
sequences handoffs, requests evidence and reports results. Main never edits
files, runs tests or Git commands, or performs reviews. Agents report back
to Main for any further delegation.

Use the roles defined in `.codex/agents/<name>.toml`. If a named role is
unavailable, Main spawns a general agent with an explicit prompt containing
the role's duties, limits, allowed files and expected output. Keep every
assignment within the user's scope. A request for refinement or review alone
does not authorise implementation.

- `ticket_refiner` refines tickets and maintains ticket documentation. Identify
  dependencies, acceptance criteria, evidence and unresolved questions.
- `implementer` carries out assigned changes, runs builds and tests and reports
  the revision, changed files, results and remaining gaps. Only this role
  may change Git state, when assigned and within the user's authorisation.
  Reviewers may inspect changes with read-only commands such as `git diff`.
- `reviewer_behavior` checks user-visible behaviour, acceptance criteria,
  failure paths and regressions.
- `reviewer_architecture` checks design decisions, component boundaries,
  data integrity and device constraints.
- `reviewer_verification` checks test coverage, reproducibility and the
  evidence for build, emulator and hardware claims.

For implementation requests, Main assigns read-only refinement to `ticket_refiner`,
then hands the scope and acceptance criteria to `implementer`. For new features,
Main has `implementer` create the branch before anyone edits files. After
implementation and checks, Main spawns three fresh reviewers for each round,
in parallel when capacity permits or in sequence otherwise.
Main coordinates any corrections and renewed review before delivering the
final report to the user.

### Review jury

1. Main gives all three reviewers the same scope, base, candidate revision
   and verification evidence. The implementer supplies the commit SHA or, for
   uncommitted work, the HEAD SHA and a reproducible snapshot of all changes.
   Include the command used to hash the binary diff against HEAD and a sorted
   SHA-256 manifest of new untracked files. Pause edits during review.
   Reviewers work independently and read-only, without access to other
   verdicts. Nobody reviews their own work.
2. Each reviewer identifies the revision and returns `APPROVE`,
   `CHANGES_REQUESTED` or `BLOCKED`. For each finding, cite a location,
   explain the impact and give a reproduction or other verifiable evidence.
   For a blocker, identify the missing evidence or access.
3. Main routes findings to the responsible agent for verification and in-scope
   fixes or counterevidence. The reviewer rechecks disputed findings. After
   changes, all three review the same updated revision again. For review-only
   requests, report findings without making changes.
4. Report jury approval only when all three approve the same revision.
   Communicate outstanding findings, blocked checks and unverified device
   behaviour explicitly.

## Git workflow

Create a separate branch from `main` for each new feature before editing files.
Use a descriptive name such as `feature/offline-collections`. Keep commits and
pushes for that feature on its branch.

Use Conventional Commits for every commit. Write the subject as
`<type>(<optional scope>): <description>`, for example `feat(library): add offline filters`
or `chore: update ignore rules`. Use `!` before the colon for breaking changes.

## Build and check

- On a fresh clone, [initialise the kit submodule](docs/README.md#first-build).
  Run `make setup` separately once `kit/pb.sh` exists.
- Run `make test-map` to find relevant cases using Python 3. Run `make test` to
  build and execute the suite in the kit container. Report which checks ran.
- Use `make run` and `make run-offline` for the emulator. To isolate sign-in data,
  use e.g. `make run PB_ENV="PBOOKORBIT_DB=/tmp/pbookorbit-dev.db"`. The database
  contains a refresh token. Keep real credentials and databases out of fixtures.

## When changing the app

- Register shared C++ files in `src/sources.pri` and QML, JS and bundled icons in
  `src/qml.qrc`. QML tests load components from disk, so a missing resource can
  escape those tests. Mirror new QML context properties and image providers from
  `src/main.cpp` in `tests/qml/main.cpp`.
- Route BookOrbit requests through `Session`. Preserve the generation checks that
  discard late replies after a query changes. For list changes, check cached startup,
  live results and offline downloads separately.
- Minimise e-ink redraws. Reuse shared list controls, `StyledText` and `units.js`.
  Check large text and night mode. Mark new strings with `qsTr` or `tr` and follow
  the [translation guide](src/i18n/TRANSLATIONS.md). Run `make translations` after
  text changes and `make icons` after changing the launcher SVG sources.
- Test isolated logic in `tests/unit/`, shared UI behaviour in `tests/qml/components/`
  and user journeys in `tests/qml/app/`. Register new C++ suites in `tests/tests.pro`.
  For app tests, use `AppTestCase` and assert visible results, files or device calls.
- Keep firmware databases read-only. Check their schemas before extending
  `CHECKED_FIRMWARE` in `src/core/systemlibrary.cpp`. Flag changes to the launcher,
  scanner or screen refresh that still need verification on a device.
