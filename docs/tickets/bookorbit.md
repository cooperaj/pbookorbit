# BookOrbit compatibility tickets

Use the [API notes](../BOOKORBIT_API.md) as a starting point.
Record the server version and advertised features for each result. Exercise
both the supported path and a response without the optional fields.

## API-01 Decide how to handle older servers

The client does not yet consult `GET /app-info`. Some servers may lack the
endpoint itself. The approach affects every ticket below.

- [ ] Compare feature detection, field-based fallback and a minimum server
  version. Record the chosen policy and the user-visible behaviour when
  capabilities are missing or the server cannot be reached.
- [ ] Cover a supported feature, a missing feature, a missing endpoint and
  an offline restart with the [fake server](../TEST_HELPERS.md#the-fake-server).
  Verify that a failed capability check does not discard downloaded books.

## API-02 Group linked editions and count works

BookOrbit 3.7 introduced `book-links`. The current
[companion key](../../src/core/bookrecords.cpp) uses title and first author.
Two unrelated works can share both.

- [ ] Use `linked` in lists and `linkedBooks` in details when available.
  Check a linked ebook and audiobook with different titles, and two
  unlinked works with the same title and first author.
- [ ] Verify one row per linked work, counts consistent with `workCount`
  and independent access to each file. Repeat with a downloaded edition
  offline and a legacy response under the policy from API-01.

## API-03 Honour libraries hidden from Series

With hidden libraries in BookOrbit 3.9, the all-libraries
[series list](../BOOKORBIT_API.md#authors-and-series) and the book query can
include different libraries. Reproduce this with one series in two libraries.

- [ ] Hide one library from Series. Check the visible books, counts and
  formats against BookOrbit when opening the series. Repeat after reloading
  cached rows and after making the library visible again.
- [ ] Verify that unrelated library and search views keep their own filters.
  Extend the [series tests](../../tests/qml/app/tst_series.qml).

## API-04 Preserve series units and order offline

BookOrbit 3.11 distinguishes volumes, chapters and issues. The
[local sort and section labels](../../src/core/pagedbooklist.cpp) currently
use `seriesIndex`, so a volume and a chapter can both appear as “1”.

- [ ] Test a series with volume 1, chapter 1, an issue, a second run and an
  unnumbered special. Distinguish units and runs using `seriesUnit` and
  `seriesVolumeIndex` from the relevant series membership.
- [ ] Download all the fixtures. After an offline restart, compare section
  labels and order with the online list, including specials at the end.
  Retain a test for older records with only `seriesIndex`.

## API-05 Use cover versions supplied with groups

The [group list](../../src/core/grouplist.cpp) derives cover versions from
book lookups. Confirm which server responses provide versions directly
before changing cache behaviour.

- [ ] Capture synthetic fixtures for series `coverVersionByBookId` and
  author `coverVersion`, including missing and partial values.
- [ ] Verify that changing a version refreshes the corresponding image and
  unchanged versions reuse the [cover cache](../LOCAL_DATA.md#covers-and-photos).
- [ ] Preserve the book lookup for formats and verify that older responses
  still display covers after a restart.
