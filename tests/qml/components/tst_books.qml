import QtQuick
import QtTest
import "../helpers"
import "../../../src/qml/books.js" as Books

// A book's records, versions and files on the device (books.js), and what Open with
// opens. Book 2's epub and book 3's m4b (its audiobook) are downloaded, and only epubs
// have an app.
UiTestCase {
    id: test
    name: "Books"

    readonly property var ebook: ({bookId: 2, fileId: 20, format: "epub", sizeBytes: 100, kind: "ebook"})
    readonly property var audiobook: ({bookId: 3, fileId: 30, format: "m4b", sizeBytes: 900, kind: "audiobook"})

    function init() {
        testApp.reset({}, {
            books: [
                {id: 2, title: "Dune", authors: ["Frank Herbert"], file: "dune.epub"},
                {id: 3, title: "Dune", authors: ["Frank Herbert"], file: "dune.m4b"},
            ],
            apps: {epub: [{app: "koreader.app", name: "KOReader"}]},
        })
    }

    function test_recordIdsEachOnce() {
        compare(Books.recordIds({id: 2, variants: [ebook, audiobook, audiobook]}), [2, 3])
        compare(Books.recordIds({id: 4}), [4])
        compare(Books.recordIds({}), [])
    }

    // The ebook's record first, as the variants are sorted, whichever record the row is
    function test_recordIdsEbookFirst() {
        compare(Books.recordIds({id: 3, variants: [ebook, audiobook]}), [2, 3])
    }

    // The row itself for its own record, the stored record for another version's
    function test_records() {
        const stored = {id: 3, title: "Dune (audio)"}
        const book = {id: 2, title: "Dune", variants: [ebook, Object.assign({book: stored}, audiobook)]}

        const records = Books.records(book)

        compare(records.length, 2)
        verify(records[0] === book, "the row for its own record")
        compare(records[1].title, "Dune (audio)")
    }

    // The ebook's record when both are on the device
    function test_recordOnDevice() {
        compare(Books.recordOnDevice({id: 3, variants: [ebook, audiobook]}, downloads), 2)
        compare(Books.recordOnDevice({id: 3, variants: [audiobook]}, downloads), 3)
        compare(Books.recordOnDevice({id: 7}, downloads), undefined)
    }

    // A version with a kind needs that kind on the device, one without any file
    function test_versionOnDevice() {
        verify(Books.versionOnDevice(audiobook, downloads))
        verify(!Books.versionOnDevice(Object.assign({}, audiobook, {kind: "ebook"}), downloads))
        verify(Books.versionOnDevice({bookId: 2, kind: ""}, downloads))
        verify(!Books.versionOnDevice({bookId: 7, kind: ""}, downloads))
    }

    // A record's book files for the info page: one per format, primary first, no covers
    function test_formatFiles() {
        const files = bookOrbit.formatFiles({id: 5, files: [
            {id: 51, format: "PDF", role: "content", sizeBytes: 300},
            {id: 50, format: "EPUB", role: "primary", sizeBytes: 100},
            {id: 52, format: "jpg", role: "cover", sizeBytes: 9},
            {id: 53, format: "epub", role: "content", sizeBytes: 200},
            {id: 54, format: "M4B", role: "content", sizeBytes: 900},
        ]})

        compare(files.map(f => f.format), ["epub", "pdf", "m4b"])
        compare(files.map(f => f.sizeBytes), [100, 300, 900])
        compare(files.map(f => f.kind), ["ebook", "ebook", "audiobook"])
    }

    // The variants, or else the file a download would pick, as a version with no kind
    function test_versions() {
        compare(Books.versions({id: 2, variants: [ebook, audiobook]}, downloads).length, 2)

        const book = {id: 5, files: [{id: 50, format: "EPUB", role: "primary", sizeBytes: 100}]}
        const versions = Books.versions(book, downloads)
        compare(versions.length, 1)
        compare(versions[0].bookId, 5)
        compare(versions[0].fileId, 50)
        compare(versions[0].kind, "")

        compare(Books.versions({id: 6, files: []}, downloads), [])
    }

    function test_formatsOnDevice() {
        compare(Books.formatsOnDevice({id: 2, variants: [ebook, audiobook]}, downloads), ["epub", "m4b"])
        compare(Books.formatsOnDevice({id: 7}, downloads), [])
    }

    // The ebook first, whichever record the row is
    function test_kindsOnDevice() {
        compare(Books.kindsOnDevice({id: 3, variants: [audiobook, ebook]}, downloads), ["ebook", "audiobook"])
        compare(Books.kindsOnDevice({id: 3, variants: [audiobook]}, downloads), ["audiobook"])
    }

    // A file on the device in a format with an app
    function test_openWithAFileOnTheDevice() {
        const target = Books.openWithTarget({id: 2, variants: [ebook, audiobook]}, downloads)

        compare(target.bookId, 2)
        compare(target.format, "epub")
        compare(target.apps[0].name, "KOReader")
        compare(target.option, undefined, "nothing to download")
    }

    // Else a version to download first
    function test_openWithDownloadsFirst() {
        const version = {bookId: 8, fileId: 80, format: "epub", sizeBytes: 100, kind: "ebook"}

        const target = Books.openWithTarget({id: 8, variants: [version]}, downloads)

        compare(target.bookId, 8)
        compare(target.option.fileId, 80)
    }

    // With a kind, only that version: the audiobook's m4b has no app
    function test_openWithOneVersion() {
        const book = {id: 2, variants: [ebook, audiobook]}

        compare(Books.openWithTarget(book, downloads, "ebook").format, "epub")
        compare(Books.openWithTarget(book, downloads, "audiobook"), null)
    }

    // A version already on the device isn't offered for download again
    function test_noDownloadOfAVersionOnTheDevice() {
        compare(Books.openWithTarget({id: 3, variants: [audiobook]}, downloads), null)
    }

    function test_nothingWithoutAnApp() {
        const version = {bookId: 9, fileId: 90, format: "pdf", sizeBytes: 100, kind: "ebook"}

        compare(Books.openWithTarget({id: 9, variants: [version]}, downloads), null)
    }

    // Without linkSelf (servers before November 2026's editions), the book's own edition
    // comes from its details
    function test_editionsWithoutLinkSelf() {
        const details = {id: 1, title: "Dune", publisher: "Chilton Books", publishedDate: "1965-08-01",
                         files: [{id: 11, format: "EPUB", role: "primary"}],
                         linkedBooks: [{bookId: 41, isLead: true, editionName: "50th Anniversary",
                                        formats: ["epub"]},
                                       {bookId: 40, publisher: "Macmillan Audio", narrators: ["Scott Brick"],
                                        formats: ["m4b"]}]}

        const editions = Books.editions(details, f => f === "m4b")

        compare(editions.map(e => e.bookId + " " + e.label + " " + e.kinds.join()),
                ["41 50th Anniversary ebook", "1 Chilton Books · 1965 ebook", "40 Scott Brick audiobook"])
        compare(Books.editions({id: 2, linkedBooks: []}, f => false), [], "none for a book alone")
    }

    function test_recordIdsIncludeTheRowsEditions() {
        compare(Books.recordIds({id: 1, variants: [ebook], editionIds: [1, 41]}), [2, 1, 41])
    }
}
