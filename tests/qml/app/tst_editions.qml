import QtQuick
import "../helpers"

// A book's editions, listed from its Book info's Edition field: every edition BookOrbit
// links it to, in BookOrbit's order, starting in the library of the list it was opened
// from. Each row is the edition alone, labelled where the series goes, and opens, downloads
// or has a menu like any other. The books are tests/fixtures/editions': Dune has four
// ebook editions in Books and two audiobooks in Audiobooks.
AppTestCase {
    name: "Editions"

    function dune(id, file, extra) {
        return Object.assign({id: id, title: "Dune", authors: ["Frank Herbert"], file: file}, extra || {})
    }

    function gets() {
        return fakeServer.requests.filter(r => r.method === "GET" && /^\/api\/v1\/books\/\d+$/.test(r.path))
                                  .map(r => r.path)
    }

    // Opens the book's Book info from a list, then its editions, and returns the page
    function openEditionsOf(title, listName) {
        tap("bookInfo", holdBook(title, listName))
        const info = find("bookInfoPage")
        tryVerify(() => find("editionField", info).visible, 5000, "the Edition field shows")
        tap("editionField", info)
        const page = find("booksOfPage")
        verify(page.visible, "the editions show")
        return page
    }

    // The rows' labels, top to bottom, once there are count of them
    function labels(count) {
        const list = find("booksOfList")
        tryCompare(list, "count", count)
        const shown = []
        for (let i = 0; i < list.count; i++)
            shown.push(list.itemAtIndex(i).book.seriesText)
        return shown
    }

    // The row for an edition, by its label
    function editionRow(label) {
        const list = find("booksOfList")
        let row = null
        tryVerify(() => {
            for (let i = 0; i < list.count; i++) {
                const item = list.itemAtIndex(i)
                if (item && item.book.seriesText === label)
                    row = item
            }
            return row !== null
        }, 5000, "a row for " + label)
        return row
    }

    function filterBy(option) {
        tap("filterButton", find("booksOfPage"))
        tap(option, find("filterMenu"))
    }

    // From the Books library: its four editions of Dune, from the details Book info has
    function test_aBooksEditionsInItsLibrary() {
        openEditions()

        const page = openEditionsOf("Dune")

        compare(page.title, "Editions / Dune")
        compare(labels(4), ["50th Anniversary", "Chilton Books · 1965", "Ace · 1990", "Heyne · 1967"])
        compare(titlesIn(find("booksOfList")), "Dune, Dune, Dune, Der Wüstenplanet")
        compare(editionRow("Chilton Books · 1965").book.statusText, "30% read")
        compare(editionRow("Ace · 1990").book.formats, ["pdf"])
        verify(!find("sortButton", page).visible, "in BookOrbit's order only")
        compare(gets(), ["/api/v1/books/1"], "no request but Dune's details")
    }

    // A list of every library has the audiobooks too, which the content type can pick out
    function test_everyLibrarysEditions() {
        openEditions()
        bookRow("Dune")
        root.openBooksOf("series", ["Dune"])
        openEditionsOf("Dune", "booksOfList")
        compare(labels(6), ["50th Anniversary", "Chilton Books · 1965", "Ace · 1990", "Heyne · 1967",
                            "Full Cast", "Scott Brick"])

        filterBy("Ebooks")

        compare(labels(2), ["Full Cast", "Scott Brick"])
    }

    // From the Audiobooks library its audiobooks, until another library is chosen
    function test_chooseAnotherLibrary() {
        openEditions()
        bookRow("Dune")
        tap("filterButton", find("bookList"))
        tap("library Audiobooks", find("filterMenu"))
        bookRow("Dune")
        openEditionsOf("Dune")
        compare(labels(2), ["Full Cast", "Scott Brick"])

        filterBy("library Books")

        compare(labels(4), ["50th Anniversary", "Chilton Books · 1965", "Ace · 1990", "Heyne · 1967"])
    }

    function test_downloadedOnly() {
        openEditions({books: [dune(43, "Der Wüstenplanet.epub")]})
        openEditionsOf("Dune")
        labels(4)

        filterBy("downloadedOnly")

        compare(labels(1), ["Heyne · 1967"])
    }

    function test_tapADownloadedEditionToOpenIt() {
        openEditions({books: [dune(43, "Der Wüstenplanet.epub")]})
        openEditionsOf("Dune")

        mouseClick(editionRow("Heyne · 1967"))

        expectOpenedInReader("/Books/Der Wüstenplanet.epub")
    }

    // Its file comes with its details
    function test_tapAnotherEditionToDownloadIt() {
        openEditions()
        openEditionsOf("Dune")

        mouseClick(editionRow("Ace · 1990"))

        expectText("Download PDF, 5.0 MB to the Books folder and open it?\n\n8.0 GB free")
        tapText("Download")
        expectOpenedInReader("/Books/Dune - Frank Herbert.pdf")
        compare(gets(), ["/api/v1/books/1", "/api/v1/books/42"])
    }

    // Its Book info is the edition's alone, and Back goes the way it came
    function test_anEditionsBookInfo() {
        openEditions()
        const page = openEditionsOf("Dune")
        const menu = find("bookMenu")
        menu.open(editionRow("Ace · 1990"))
        menu.show()

        tap("bookInfo", menu)

        const info = find("bookInfoPage")
        verify(info.visible)
        tryVerify(() => find("fileCells", info).cells.find(c => c[0] === "Format")[1] === "PDF", 5000, "its file")
        tryCompare(find("editionField", info), "value", "Ace · 1990")
        verify(!find("kindSwitch", info).visible, "it has only an ebook")

        tap("backButton", info)
        verify(page.visible, "the editions")
        compare(labels(4).length, 4)
        tap("backButton", page)
        verify(info.visible, "Dune's Book info")
        tryCompare(find("editionField", info), "value", "Chilton Books · 1965")
        tap("backButton", info)
        verify(find("bookList").visible, "the library")
    }

    // Offline, only those on the device, from the saved details
    function test_offlineOnlyTheEditionsOnTheDevice() {
        const summary = (id, publisher, year, formats, library) => ({
            bookId: id, libraryId: library || 1, libraryName: library === 2 ? "Audiobooks" : "Books",
            title: id === 43 ? "Der Wüstenplanet" : "Dune", formats: formats || ["epub"],
            publisher: publisher, publishedYear: year})
        const all = [summary(1, "Chilton Books", 1965), summary(43, "Heyne", 1967),
                     summary(40, "Macmillan Audio", 2006, ["m4b"], 2)]
        const details = id => ({id: id, linkGroupId: 7, linkSelf: all.find(e => e.bookId === id),
                                linkedBooks: all.filter(e => e.bookId !== id)})
        const linked = {groupId: 7, memberCount: 3, books: []}
        open(savedSession, {offline: true, books: [
            dune(1, "Dune.epub", {libraryId: 1, files: [{id: 11, format: "epub", role: "primary"}], linked: linked,
                                  details: details(1)}),
            dune(43, "Der Wüstenplanet.epub", {libraryId: 1, title: "Der Wüstenplanet", linked: linked,
                                               files: [{id: 431, format: "epub", role: "primary"}],
                                               details: details(43)})]})
        tryCompare(find("bookList"), "count", 1)

        openEditionsOf(find("bookList").itemAtIndex(0).book.title)

        // Neither read, so the newest first
        compare(labels(2), ["Heyne · 1967", "Chilton Books · 1965"])
    }
}
