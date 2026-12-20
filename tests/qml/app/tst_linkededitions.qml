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

    // Offline, downloaded editions of a work are one row: the one last opened, else
    // BookOrbit's lead edition, else the lowest id
    function edition(id, file, details) {
        return {id: id, libraryId: 1, title: "Dune", authors: ["Frank Herbert"], file: file,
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
}
