import QtQuick
import "../helpers"

// A book's editions as BookOrbit links them (an ebook and its audiobook, other publishers,
// a translation) show as one row, with the formats of the editions in the list's library,
// or of every library for lists of every library. The books are tests/fixtures/editions'.
AppTestCase {
    name: "LinkedEditions"

    function asked(path) {
        return fakeServer.requests.filter(r => r.path === path && r.method === "POST")
    }

    function test_theLibraryShowsOneRowPerWork() {
        openEditions()

        tryVerify(() => titlesIn(find("bookList")) === "Dune, Dungeon Crawler Carl, Hyperion, Project Hail Mary",
                  5000, "a row per work: " + titlesIn(find("bookList")))
        compare(bookRow("Dungeon Crawler Carl").book.formats, ["epub", "m4b"])
        const pages = asked("/api/v1/libraries/1/books")
        compare(pages.length, 1, "one request for the page")
        verify(pages[0].body.collapseLinked, "folded by the server")
    }

    // Dune's audiobooks are in Audiobooks, so the Books library leaves them out
    function test_editionsFromOtherLibrariesOnlyInListsOfEveryLibrary() {
        openEditions()
        const dune = bookRow("Dune")
        compare(dune.book.id, 1, "the edition read last")
        compare(dune.book.formats, ["epub", "pdf"])

        root.openBooksOf("series", ["Dune"])

        const row = bookRow("Dune", "booksOfList")
        compare(row.book.formats, ["epub", "pdf", "m4b", "mp3"])
        const audiobook = row.book.variants.find(v => v.kind === "audiobook")
        compare(audiobook.editionIds, [40, 44], "to look up, in BookOrbit's order of ids")
    }

    // Searches look in every library to start with
    function test_searchShowsLinkedEditionsOnce() {
        openEditions()
        fakeServer.respond("POST", "/api/v1/books/query", 200, "editions/dune-series-folded.json",
                           {q: "herbert", collapseLinked: true})
        bookRow("Dune")
        tap("searchButton")

        type("searchField", "herbert")

        tryVerify(() => titlesIn(find("searchResults")) === "Dune", 5000, "one row")
        compare(bookRow("Dune", "searchResults").book.formats, ["epub", "pdf", "m4b", "mp3"])
    }

    // A collection's books can be in any library, and so can their editions
    function test_collectionRowsHaveEditionsFromEveryLibrary() {
        fakeServer.respond("GET", "/api/v1/collections", 200, "collections/list.json")
        fakeServer.respond("POST", "/api/v1/collections/2/books/query", 200, "editions/books-folded.json")
        fakeServer.respond("POST", "/api/v1/collections/2/books/jump-buckets", 200,
                           "editions/books-jump-buckets-folded.json")
        openEditions()
        bookRow("Dune")
        tap("CollectionsTab")

        mouseClick(groupRow("collectionsPage", "Classics"))

        compare(bookRow("Dune", "booksOfList").book.formats, ["epub", "pdf", "m4b", "mp3"])
        compare(asked("/api/v1/books/query").length, 0, "no other request for them")
    }

    // Series, authors and collections count a work's editions once, before their books are
    // looked up (the server's workCount) and after
    function test_seriesCountWorks() {
        openEditions()
        bookRow("Dune")

        tap("SeriesTab")

        tryVerify(() => groupRows("seriesPage") === "Dune (1), Dungeon Crawler Carl (1), Hyperion Cantos (1)",
                  5000, groupRows("seriesPage"))
        const dune = find("seriesPage").list.itemAtIndex(0)
        tryVerify(() => dune.group.formats.length > 0, 5000, "its books looked up")
        compare(groupRows("seriesPage"), "Dune (1), Dungeon Crawler Carl (1), Hyperion Cantos (1)")
    }

    function test_authorsCountWorks() {
        openEditions()
        bookRow("Dune")

        tap("AuthorsTab")

        const herbert = groupRow("authorsPage", "Frank Herbert")
        compare(herbert.group.bookCount, 1, "six editions, one work")
        tryVerify(() => herbert.group.formats.length > 0, 5000, "their books looked up")
        compare(herbert.group.bookCount, 1, "still one")
        compare(groupRow("authorsPage", "Matt Dinniman").group.bookCount, 1, "an ebook and its audiobook")
    }

    // A collection has no workCount, so its count is right once its books are looked up
    function test_collectionsCountWorks() {
        fakeServer.respond("GET", "/api/v1/collections", 200, "collections/list.json")
        fakeServer.respond("POST", "/api/v1/collections/2/books/query", 200, "editions/books.json")
        openEditions()
        bookRow("Dune")

        tap("CollectionsTab")

        tryVerify(() => groupRows("collectionsPage").indexOf("Classics (4)") >= 0, 5000,
                  "eight records, four works: " + groupRows("collectionsPage"))
    }

    function test_offlineSeriesCountDownloadedEditionsOnce() {
        const books = [edition(1, "Dune.epub"), edition(41, "Dune 50th.epub")]
        open(savedSession, {offline: true, books: books})
        tryCompare(find("bookList"), "count", 1)

        tap("SeriesTab")

        tryVerify(() => groupRows("seriesPage") === "Dune (1)", 5000, groupRows("seriesPage"))
    }

    // Offline, downloaded editions of a work are one row: the one last opened, else
    // BookOrbit's lead edition, else the lowest id
    function edition(id, file, details) {
        return {id: id, libraryId: 1, title: "Dune", authors: ["Frank Herbert"], seriesName: "Dune", file: file,
                files: [{id: id * 10 + 1, format: "epub", role: "primary", sizeBytes: 1000}],
                linked: {groupId: 7, memberCount: 3, books: []}, details: details || {}}
    }
    function openOfflineWithDune(opened) {
        const books = [edition(1, "Dune.epub"), edition(41, "Dune 50th.epub", {linkIsLead: true}),
                       edition(42, "Dune Ace.epub")]
        open(savedSession, {offline: true, books: books, firmware: "U700k3.6.10.2359", opened: opened})
        tryCompare(find("bookList"), "count", 1)
        return find("bookList").itemAtIndex(0).book
    }

    function test_offlineTheEditionLastOpenedShows() {
        compare(openOfflineWithDune({"Dune Ace.epub": "2026-11-14T12:00:00Z"}).id, 42)
    }

    function test_offlineTheLeadEditionShowsWhenNoneWasOpened() {
        compare(openOfflineWithDune({}).id, 41)
    }

    function gets(path) {
        return fakeServer.requests.filter(r => r.path === path && r.method === "GET").length
    }

    function dune(id, file) {
        return {id: id, title: "Dune", authors: ["Frank Herbert"], file: file}
    }

    // Dungeon Crawler Carl's audiobook is another edition, whose file comes with its details
    function test_aKindOnlyAnotherEditionHasDownloadsFromIt() {
        openEditions()

        mouseClick(bookRow("Dungeon Crawler Carl"))

        expectText("Download the ebook (EPUB, 1.9 MB) or the audiobook (M4B, 476.8 MB) and open it?\n\n8.0 GB free")
        tapText("Audiobook")
        expectOpenedInPlayer("/Audio Books/Dungeon Crawler Carl - Matt Dinniman.m4b")
        compare(gets("/api/v1/books/21"), 1)
        compare(gets("/api/v1/books/20"), 0, "not the row's own, with one edition of each kind")
    }

    // In a list of every library Dune has two audiobooks. The first in BookOrbit's order is
    // offered, named, as is the ebook.
    function test_aKindWithSeveralEditionsOffersTheFirst() {
        openEditions()
        bookRow("Dune")
        root.openBooksOf("series", ["Dune"])

        mouseClick(bookRow("Dune", "booksOfList"))

        expectText("Download the ebook (Chilton Books · 1965, EPUB, 1.9 MB) or the audiobook (Full Cast, MP3, 581.7 MB)"
                   + " and open it?\n\n8.0 GB free")
        tapText("Audiobook")
        expectOpenedInPlayer(".mp3")
        compare(gets("/api/v1/books/1"), 1, "the row's own, to put them in order")
        compare(gets("/api/v1/books/44"), 1, "not again once it's downloaded")
        compare(gets("/api/v1/books/40"), 0)
    }

    // A press before the edition's details are in waits for them
    function test_aPressWaitsForTheEditionsFile() {
        openEditions()
        fakeServer.hold("GET", "/api/v1/books/21")
        mouseClick(bookRow("Dungeon Crawler Carl"))
        tapText("Audiobook")
        verify(find("downloadDialog").visible, "it waits")

        fakeServer.release("GET", "/api/v1/books/21")

        expectOpenedInPlayer("/Audio Books/Dungeon Crawler Carl - Matt Dinniman.m4b")
    }

    function test_anEditionThatCantBeLookedUpSaysSo() {
        openEditions()
        fakeServer.respondJson("GET", "/api/v1/books/21", 500, {})

        mouseClick(bookRow("Dungeon Crawler Carl"))

        expectText("Couldn't get the book's files from the server.")
        tapText("Close")
    }

    // Tapping a book opens whichever of its editions is on the device
    function test_aTapOpensAnotherEditionOnTheDevice() {
        openEditions({books: [dune(43, "Der Wüstenplanet.epub")]})

        mouseClick(bookRow("Dune"))

        expectOpenedInReader("/Books/Der Wüstenplanet.epub")
    }

    // Deleting from the list deletes the row's editions on the device
    function test_deleteFromTheListDeletesEveryEdition() {
        openEditions({books: [dune(1, "Dune.epub"), dune(42, "Dune.pdf")]})

        tapText("Delete", holdBook("Dune"))
        tapText("Yes", find("deleteDialog"))

        compare(testApp.filesIn("Books"), [])
    }
}
