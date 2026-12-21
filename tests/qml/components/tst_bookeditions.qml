import QtQuick
import QtTest
import "../helpers"
import "../../../src/qml"

// A list row's editions (BookEditions), from the books in tests/fixtures/editions: those
// in the row's library, a kind's editions, the edition each kind starts on, and each
// edition's details fetched once. Their order and labels are tst_bookrecords'.
UiTestCase {
    id: test
    name: "BookEditions"

    readonly property var savedSession: ({serverUrl: fakeServer.url, username: "reader",
                                          refreshToken: "saved-token"})
    // Dune's row as the Books library shows it, and as a list of every library does
    readonly property var ownEbook: ({bookId: 1, fileId: 11, format: "epub", sizeBytes: 1950000, kind: "ebook"})
    readonly property var duneInBooks: ({id: 1, title: "Dune", editionIds: [1, 41, 42, 43], variants: [ownEbook]})
    readonly property var duneEverywhere: ({id: 1, title: "Dune", editionIds: [1, 40, 41, 42, 43, 44],
                                            variants: [ownEbook]})

    Component {
        id: editionsOf
        BookEditions {}
    }

    function init() {
        fakeServer.reset()
        fakeServer.respondFrom("editions/routes.json")
    }

    function make(book, options) {
        testApp.reset(savedSession, options || {})
        const editions = createTemporaryObject(editionsOf, test, {book: book})
        verify(editions)
        editions.loadEditions()
        tryVerify(() => editions.ready, 5000, "the row's details arrive")
        return editions
    }

    function labels(editions) {
        return editions.map(e => e.label).join(", ")
    }

    // In Books, Dune's four ebooks and not its audiobooks, which are in Audiobooks
    function test_aRowsEditionsAreThoseInItsLibrary() {
        const editions = make(duneInBooks)

        compare(labels(editions.editions), "50th Anniversary, Chilton Books · 1965, Ace · 1990, Heyne · 1967")
    }

    // An audiobook's narrator names it when it has no edition name
    function test_aKindsEditions() {
        const editions = make(duneEverywhere)

        compare(labels(editions.editionsOf("audiobook")), "Full Cast, Scott Brick")
        compare(editions.editionsOf("ebook").length, 4)
    }

    // The row's own for its kind, the first for another, or one on the device
    function test_startingEditions() {
        let editions = make(duneEverywhere)
        compare(editions.startingEdition("ebook").bookId, 1, "the row's own")
        compare(editions.startingEdition("audiobook").bookId, 44, "the first audiobook")

        editions = make(duneEverywhere, {books: [{id: 40, title: "Dune", authors: ["Frank Herbert"],
                                                  file: "Dune.m4b"}]})
        compare(editions.startingEdition("audiobook").bookId, 40, "the one on the device")
    }

    // Each edition's files come from its own details, asked for once
    function test_anEditionsVersionsFromItsDetails() {
        const editions = make(duneInBooks)
        compare(editions.version(42, "ebook"), null, "not known yet")

        editions.load(42)
        editions.load(42)
        editions.loadEditions()

        tryVerify(() => editions.version(42, "ebook") !== null, 5000, "its details arrive")
        compare(editions.version(42, "ebook").fileId, 421)
        compare(editions.version(42, "audiobook"), null, "it has no audiobook")
        compare(editions.entry(42).title, "Dune")
        verify(editions.entry(1) === editions.book, "the row itself for its own record")
        compare(fakeServer.requestsTo("GET", "/api/v1/books/42").length, 1)
        compare(fakeServer.requestsTo("GET", "/api/v1/books/1").length, 1)
    }
}
