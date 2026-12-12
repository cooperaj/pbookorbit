import QtQuick
import "../helpers"

// Series in the library: a series with two or more books is one row, as on the Series tab,
// which opens its books. The server folds them (collapseSeries): here Dune, three books,
// and Hyperion Cantos, of which the library has only Hyperion. Offline, and with
// Downloaded only, the app folds the downloaded books itself.
AppTestCase {
    name: "SeriesInLibrary"

    readonly property var savedSession: ({serverUrl: "https://books.example.com", username: "reader",
                                          refreshToken: "saved-token"})

    function openCollapsedLibrary() {
        openLibrary("libraries/collapsed.json")
        // Dune's books in series order, for its page, from the server's only library
        fakeServer.respond("POST", "/api/v1/libraries/1/books", 200, "series/dune-books.json",
                           {sort: [{field: "seriesIndex"}]})
        tryCompare(find("bookList"), "count", 3)
    }

    function test_theLibraryAsksForSeriesFolded() {
        openCollapsedLibrary()

        const listed = fakeServer.requests.filter(r => r.path === "/api/v1/libraries/1/books" && r.body.sort)
        verify(listed.length > 0, "the library was listed")
        verify(listed.every(r => r.body.collapseSeries === true), "with series folded")
        const buckets = fakeServer.requests.filter(r => r.path === "/api/v1/libraries/1/books/jump-buckets")
        verify(buckets.length > 0 && buckets.every(r => r.body.collapseSeries === true),
               "and its sections the same")
    }

    // Its name, its first book's author, how many books, and two covers; a series of one
    // book is that book
    function test_aSeriesShowsAsOneRow() {
        openCollapsedLibrary()

        compare(titlesIn(find("bookList")), "Dune, Hyperion, Neuromancer")
        const dune = bookRow("Dune")
        verify(dune.isSeries, "Dune is a series")
        compare(dune.details, ["3 books"])
        compare(dune.subtitle, "Frank Herbert")
        compare(dune.formats, [], "no formats of its first book's")
        verify(find("frontCover", dune).visible && find("backCover", dune).visible, "two covers stacked")
        verify(!bookRow("Hyperion").isSeries, "a series of one book is that book")
        verify(!bookRow("Neuromancer").isSeries)
    }

    function test_tappingASeriesOpensItsBooks() {
        openCollapsedLibrary()

        mouseClick(bookRow("Dune"))

        const page = find("booksOfPage")
        tryVerify(() => page.visible, 5000, "the series' books show")
        compare(page.title, "Series / Dune")
        bookRow("Dune Messiah", "booksOfList")
        verify(fakeServer.requests.some(r => r.path === "/api/v1/libraries/1/books" && r.body.sort
                                             && r.body.sort[0].field === "seriesIndex"
                                             && JSON.stringify(r.body.filter).indexOf("\"Dune\"") >= 0
                                             && !r.body.collapseSeries),
               "its books asked for in series order, not folded")
        compare(inkview.openedBooks.length, 0, "no book opened")
    }

    // Holding a series row opens no book menu
    function test_aSeriesHasNoBookMenu() {
        openCollapsedLibrary()

        verify(!bookRow("Dune").holdable)
    }

    // Offline the downloaded books are listed, and those of one series fold into its row
    function test_offlineTheDownloadedBooksOfASeriesFold() {
        open(savedSession, {offline: true, books: [
            {id: 1, title: "Dune", authors: ["Frank Herbert"], seriesName: "Dune", seriesIndex: 1,
             addedAt: "2026-01-03T10:00:00.000Z", formats: ["epub"], file: "Dune.epub"},
            {id: 6, title: "Dune Messiah", authors: ["Frank Herbert"], seriesName: "Dune", seriesIndex: 2,
             addedAt: "2026-01-04T10:00:00.000Z", formats: ["epub"], file: "Dune Messiah.epub"},
            {id: 2, title: "Hyperion", authors: ["Dan Simmons"], seriesName: "Hyperion Cantos", seriesIndex: 1,
             addedAt: "2026-01-02T10:00:00.000Z", formats: ["epub"], file: "Hyperion.epub"},
            {id: 3, title: "Neuromancer", authors: ["William Gibson"],
             addedAt: "2026-01-01T10:00:00.000Z", formats: ["epub"], file: "Neuromancer.epub"},
        ]})

        const list = find("bookList")
        tryCompare(list, "count", 3)
        compare(titlesIn(list), "Dune, Hyperion, Neuromancer")
        const dune = bookRow("Dune")
        verify(dune.isSeries, "Dune is a series")
        compare(dune.details, ["2 books"])
        compare(dune.book.covers.map(c => c.id), [1, 6], "its books' covers, in series order")
        verify(!bookRow("Hyperion").isSeries)
    }
}
