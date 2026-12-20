import QtQuick
import "../helpers"

// Getting a book onto the device. Tapping a book that isn't on it offers to download it,
// and once downloaded it opens: an ebook in the system's reader, an audiobook in its
// audiobook player. The server has Dune (an ebook), The Martian (an audiobook) and Project
// Hail Mary (both), and the books with linked editions are tests/fixtures/editions'. The
// device has 8 GB free unless a test says otherwise. inkview records what's opened, and the
// library scans asked for, instead of doing them.
AppTestCase {
    name: "GettingBooks"

    readonly property string duneDownload: "/api/v1/books/files/11/download"
    readonly property string duneOffer: "Download EPUB, 1.9 MB to the Books folder and open it?\n\n8.0 GB free"

    function openDownloadsLibrary(options) {
        openLibrary("libraries/downloads.json", "libraries/downloads-jump-buckets.json", options)
    }

    function serveDune() {
        fakeServer.respondFile(duneDownload, "files/book.epub", "Dune - Frank Herbert.epub")
    }

    function test_aUserCanDownloadABookAndReadIt() {
        openDownloadsLibrary()
        serveDune()

        mouseClick(bookRow("Dune"))
        expectText(duneOffer)
        tapText("Download")

        expectNoText(duneOffer)
        expectOpenedInReader("/Books/Dune - Frank Herbert.epub")
        compare(testApp.filesIn("Books"), ["Dune - Frank Herbert.epub"], "saved under the server's name")
        compare(inkview.libraryScans, 1, "the system library is asked to find it")
        expectOnDevice("Dune", "epub")

        compare(testApp.epubFileId(1, "Dune - Frank Herbert.epub"), 11)
        reopen()
        expectOnDevice("Dune", "epub")
        compare(testApp.epubFileId(1, "Dune - Frank Herbert.epub"), 11)
        compare(testApp.epubFileId(2, "Dune - Frank Herbert.epub"), -1)
    }

    function test_anAudiobookDownloadsToTheAudioBooksFolderAndPlays() {
        openDownloadsLibrary()
        fakeServer.respondFile("/api/v1/books/files/41/download", "files/book.m4b", "The Martian.m4b")
        const offer = "Download M4B, 591.3 MB to the Audio Books folder and open it?\n\n8.0 GB free"

        mouseClick(bookRow("The Martian"))
        expectText(offer)
        tapText("Download")

        expectNoText(offer)
        expectOpenedInPlayer("/Audio Books/The Martian.m4b")
        compare(testApp.filesIn("Audio Books"), ["The Martian.m4b"])
        compare(testApp.filesIn("Books"), [], "nothing in Books")
        expectOnDevice("The Martian", "m4b")
    }

    // The Hobbit: an MP3 audiobook in three tracks of 100 MB each
    readonly property string hobbitOffer: "Download MP3, 286.1 MB to the Audio Books folder and open it?\n\n8.0 GB free"

    // On firmware whose audiobook player's database the app can read (empty to begin with)
    readonly property var playerFirmware: ({firmware: "U700k3.6.10.2359"})

    function openHobbit(options) {
        openLibrary("libraries/multitrack.json", "libraries/multitrack-jump-buckets.json",
                    options || Object.assign({opened: {}}, playerFirmware))
    }

    function serveHobbit(names) {
        for (let i = 0; i < names.length; i++)
            fakeServer.respondFile("/api/v1/books/files/" + (61 + i) + "/download", "files/book.m4b", names[i])
    }

    // All its tracks, into a folder of its own, given to the player together so it makes
    // one book of them, then playing from the first
    function test_anAudiobookInSeveralFilesDownloadsWhole() {
        openHobbit()
        serveHobbit(["01 An Unexpected Party.mp3", "02 Roast Mutton.mp3", "10 Not at Home.mp3"])

        mouseClick(bookRow("The Hobbit"))
        expectText(hobbitOffer)
        tapText("Download")

        expectNoText(hobbitOffer)
        expectAddedToPlayerThenPlayed(["/Audio Books/The Hobbit/01 An Unexpected Party.mp3",
                                       "/Audio Books/The Hobbit/02 Roast Mutton.mp3",
                                       "/Audio Books/The Hobbit/10 Not at Home.mp3"])
        compare(testApp.foldersIn("Audio Books"), ["The Hobbit"])
        compare(testApp.filesIn("Audio Books"), [], "no tracks loose in Audio Books")
        compare(testApp.filesIn("Audio Books/The Hobbit"),
                ["01 An Unexpected Party.mp3", "02 Roast Mutton.mp3", "10 Not at Home.mp3"],
                "every track, under the server's names, the cover left out")
        compare(inkview.libraryScans, 1, "one library scan for the whole book")
        expectOnDevice("The Hobbit", "mp3")

        reopen(playerFirmware)
        expectOnDevice("The Hobbit", "mp3")
    }

    // Once the player has the book, it plays straight away
    function test_anAudiobookThePlayerHasPlaysAtOnce() {
        openHobbit()
        serveHobbit(["01 An Unexpected Party.mp3", "02 Roast Mutton.mp3", "10 Not at Home.mp3"])
        mouseClick(bookRow("The Hobbit"))
        tapText("Download")
        expectAddedToPlayerThenPlayed(["01 An Unexpected Party.mp3", "02 Roast Mutton.mp3", "10 Not at Home.mp3"])

        reopen(playerFirmware)
        mouseClick(bookRow("The Hobbit"))

        expectOpenedInPlayer("/Audio Books/The Hobbit/01 An Unexpected Party.mp3")
    }

    // Where the app can't read the player's database, it gives the player a moment to add
    // the tracks before playing
    function test_withoutThePlayersDatabaseAnAudiobookPlaysAfterAMoment() {
        openHobbit({})
        serveHobbit(["01 An Unexpected Party.mp3", "02 Roast Mutton.mp3", "10 Not at Home.mp3"])
        mouseClick(bookRow("The Hobbit"))
        tapText("Download")

        tryVerify(() => inkview.openedTasks.length > 0, 5000, "the player started")
        compare(inkview.openedTasks[0].args.length, 3, "with every track to add")
        compare(inkview.openedTasks.length, 1, "not playing yet")
        tryVerify(() => inkview.openedTasks.length > 1, 8000, "played after a moment")
        verify(inkview.openedTasks[1].args[1].endsWith("/Audio Books/The Hobbit/01 An Unexpected Party.mp3"))
        compare(inkview.openedTasks[1].args[0], "--bookPlay")
    }

    // An empty folder of the book's name, its tracks deleted elsewhere, is used again
    function test_anEmptyFolderOfTheBooksNameIsUsedAgain() {
        openHobbit()
        testApp.makeFolder("Audio Books/The Hobbit")
        serveHobbit(["01 An Unexpected Party.mp3", "02 Roast Mutton.mp3", "10 Not at Home.mp3"])
        mouseClick(bookRow("The Hobbit"))
        tapText("Download")

        expectAddedToPlayerThenPlayed(["/Audio Books/The Hobbit/01 An Unexpected Party.mp3",
                                       "/Audio Books/The Hobbit/02 Roast Mutton.mp3",
                                       "/Audio Books/The Hobbit/10 Not at Home.mp3"])
        compare(testApp.foldersIn("Audio Books"), ["The Hobbit"], "no The Hobbit (2)")
    }

    // Names that wouldn't sort in track order get its position in front
    function test_tracksAreNumberedIfTheirNamesArentInOrder() {
        openHobbit()
        serveHobbit(["Prologue.mp3", "Chapter 1.mp3", "Chapter 2.mp3"])

        mouseClick(bookRow("The Hobbit"))
        tapText("Download")

        expectAddedToPlayerThenPlayed(["1 - Prologue.mp3", "2 - Chapter 1.mp3", "3 - Chapter 2.mp3"])
        compare(testApp.filesIn("Audio Books/The Hobbit"),
                ["1 - Prologue.mp3", "2 - Chapter 1.mp3", "3 - Chapter 2.mp3"])
    }

    // A book in disc folders (Disc 1/01 - Track.mp3, Disc 2/01 - Track.mp3) comes as files
    // of the same name, in disc order: they keep it, numbered
    function test_aMultiDiscAudiobooksTracksStayInDiscOrder() {
        openHobbit()
        serveHobbit(["01 - Track.mp3", "02 - Track.mp3", "01 - Track.mp3"])

        mouseClick(bookRow("The Hobbit"))
        tapText("Download")

        expectAddedToPlayerThenPlayed(["1 - 01 - Track.mp3", "2 - 02 - Track.mp3", "3 - 01 - Track (2).mp3"])
        compare(testApp.filesIn("Audio Books/The Hobbit"),
                ["1 - 01 - Track.mp3", "2 - 02 - Track.mp3", "3 - 01 - Track (2).mp3"])
        expectOnDevice("The Hobbit", "mp3")
    }

    // A track that fails takes the ones before it with it
    function test_anAudiobookThatFailsPartWayLeavesNothingBehind() {
        openHobbit()
        serveHobbit(["01 An Unexpected Party.mp3", "02 Roast Mutton.mp3"])
        fakeServer.respond("GET", "/api/v1/books/files/63/download", 500, "server-error.json")

        mouseClick(bookRow("The Hobbit"))
        tapText("Download")

        expectText("The server couldn't send the book (HTTP 500)")
        compare(testApp.foldersIn("Audio Books"), [], "no folder left")
        compare(testApp.filesIn("Audio Books"), [])
        expectNotOnDevice("The Hobbit")
        compare(inkview.openedTasks.length, 0, "nothing opened")
        compare(inkview.libraryScans, 0, "no library scan")
    }

    function test_aBookWithBothVersionsDownloadsTheOneChosen() {
        openDownloadsLibrary()
        fakeServer.respondFile("/api/v1/books/files/52/download", "files/book.m4b", "Project Hail Mary.m4b")
        const offer = "Download the ebook (EPUB, 2.3 MB) or the audiobook (M4B, 1.1 GB) and open it?\n\n8.0 GB free"

        mouseClick(bookRow("Project Hail Mary"))
        expectText(offer)
        tapText("Audiobook")

        expectNoText(offer)
        expectOpenedInPlayer("/Audio Books/Project Hail Mary.m4b")
        compare(testApp.filesIn("Audio Books"), ["Project Hail Mary.m4b"])
        compare(testApp.filesIn("Books"), [], "not the ebook")
        expectOnDevice("Project Hail Mary", "m4b")
    }

    // From the book's menu, choosing the app it opens in
    function test_aUserCanDownloadABookToReadInAnotherApp() {
        openDownloadsLibrary({apps: {epub: [{app: "koreader.app", name: "KOReader"},
                                            {app: "eink-reader.app", name: "PB Reader"}]}})
        serveDune()
        const offer = "Download EPUB, 1.9 MB to the Books folder and open it in PB Reader?\n\n8.0 GB free"

        const menu = holdBook("Dune")
        tapText("Open with", menu)
        // The second, so it's the choice that counts and not the order
        tapText("PB Reader", menu)
        expectText(offer)
        tapText("Download")

        expectNoText(offer)
        expectOpenedInReader("/Books/Dune - Frank Herbert.epub", "eink-reader.app")
        expectOnDevice("Dune", "epub")
    }

    // Another file of the same name stays as it was, and the book is the new one
    function test_aDownloadDoesntOverwriteAFileOfTheSameName() {
        openDownloadsLibrary({files: ["Dune - Frank Herbert.epub"]})
        serveDune()

        mouseClick(bookRow("Dune"))
        tapText("Download")

        expectOpenedInReader("/Books/Dune - Frank Herbert (2).epub")
        compare(testApp.filesIn("Books"), ["Dune - Frank Herbert (2).epub", "Dune - Frank Herbert.epub"])

        reopen()
        mouseClick(bookRow("Dune"))
        expectOpenedInReader("/Books/Dune - Frank Herbert (2).epub")
    }

    // A failed download leaves nothing behind
    function test_aFailedDownloadCanBeTriedAgain() {
        openDownloadsLibrary()
        fakeServer.respond("GET", duneDownload, 500, "server-error.json")

        mouseClick(bookRow("Dune"))
        tapText("Download")

        expectText("The server couldn't send the book (HTTP 500)")
        compare(testApp.filesIn("Books"), [], "no part file left")
        expectNotOnDevice("Dune")
        compare(inkview.openedBooks.length, 0, "nothing opened")

        serveDune()
        tapText("Try again")

        expectOpenedInReader("/Books/Dune - Frank Herbert.epub")
        compare(testApp.filesIn("Books"), ["Dune - Frank Herbert.epub"])
        expectOnDevice("Dune", "epub")
    }

    function test_cancellingADownloadLeavesNothingBehind() {
        openDownloadsLibrary()
        serveDune()
        fakeServer.hold("GET", duneDownload)

        mouseClick(bookRow("Dune"))
        tapText("Download")
        expectText(/^Downloading EPUB, 1.9 MB/)
        tapText("Cancel")
        fakeServer.release("GET", duneDownload)
        wait(300)

        expectNoText(/^Downloading /)
        compare(testApp.filesIn("Books"), [], "nothing saved, no part file left")
        expectNotOnDevice("Dune")
        compare(inkview.openedBooks.length, 0, "nothing opened")
        compare(inkview.libraryScans, 0, "no library scan")
    }

    function martianRequests() {
        return fakeServer.requests.filter(r => r.path === "/api/v1/books/files/41/download").length
    }

    // A book bigger than the space left isn't downloaded
    function test_aBookThatWontFitIsntDownloaded() {
        openDownloadsLibrary({freeSpace: 512 * 1024 * 1024})

        mouseClick(bookRow("The Martian"))
        expectText("M4B, 591.3 MB won't fit in the Audio Books folder.\n\n512.0 MB free")
        expectNoText("Download")
        tapText("Close")

        expectNoText(/won't fit/)
        compare(martianRequests(), 0, "not asked for")
        compare(testApp.filesIn("Audio Books"), [], "nothing saved")
        expectNotOnDevice("The Martian")
    }

    // With both versions, the one that fits can still be had
    function test_onlyTheVersionThatFitsDownloads() {
        openDownloadsLibrary({freeSpace: 100 * 1024 * 1024})
        fakeServer.respondFile("/api/v1/books/files/51/download", "files/book.epub", "Project Hail Mary.epub")
        const offer = "Download the ebook (EPUB, 2.3 MB) or the audiobook (M4B, 1.1 GB) and open it?"
                      + "\n\n100.0 MB free"

        mouseClick(bookRow("Project Hail Mary"))
        tapText("Audiobook")
        expectText("M4B, 1.1 GB won't fit in the Audio Books folder.\n\n100.0 MB free")
        tapText("Close")

        mouseClick(bookRow("Project Hail Mary"))
        expectText(offer)
        tapText("Ebook")

        expectOpenedInReader("/Books/Project Hail Mary.epub")
        compare(testApp.filesIn("Audio Books"), [], "not the audiobook")
    }

    // Dungeon Crawler Carl's audiobook is another edition, whose file comes with its details
    function test_aKindOnlyAnotherEditionHasDownloadsFromIt() {
        openLinkedLibrary()

        mouseClick(bookRow("Dungeon Crawler Carl"))

        expectText("Download the ebook (EPUB, 1.9 MB) or the audiobook (M4B, 476.8 MB) and open it?\n\n8.0 GB free")
        tapText("Audiobook")
        expectOpenedInPlayer("/Audio Books/Dungeon Crawler Carl - Matt Dinniman.m4b")
        compare(fakeServer.requestsTo("GET", "/api/v1/books/21").length, 1)
        compare(fakeServer.requestsTo("GET", "/api/v1/books/20").length, 0, "not the row's own, with one edition of each kind")
    }

    // In a list of every library Dune has two audiobooks. The first in BookOrbit's order is
    // offered, named, as is the ebook.
    function test_aKindWithSeveralEditionsOffersTheFirst() {
        openLinkedLibrary()
        bookRow("Dune")
        openSeries("Dune")

        mouseClick(bookRow("Dune", "booksOfList"))

        expectText("Download the ebook (Chilton Books · 1965, EPUB, 1.9 MB) or the audiobook (Full Cast, MP3, 581.7 MB)"
                   + " and open it?\n\n8.0 GB free")
        tapText("Audiobook")
        expectOpenedInPlayer(".mp3")
        compare(fakeServer.requestsTo("GET", "/api/v1/books/1").length, 1, "the row's own, to put them in order")
        compare(fakeServer.requestsTo("GET", "/api/v1/books/44").length, 1, "not again once it's downloaded")
        compare(fakeServer.requestsTo("GET", "/api/v1/books/40").length, 0)
    }

    // A press before the edition's details are in waits for them
    function test_aPressWaitsForTheEditionsFile() {
        openLinkedLibrary()
        fakeServer.hold("GET", "/api/v1/books/21")
        mouseClick(bookRow("Dungeon Crawler Carl"))
        tapText("Audiobook")
        verify(find("downloadDialog").visible, "it waits")

        fakeServer.release("GET", "/api/v1/books/21")

        expectOpenedInPlayer("/Audio Books/Dungeon Crawler Carl - Matt Dinniman.m4b")
    }

    function test_anEditionThatCantBeLookedUpSaysSo() {
        openLinkedLibrary()
        fakeServer.respondJson("GET", "/api/v1/books/21", 500, {})

        mouseClick(bookRow("Dungeon Crawler Carl"))

        expectText("Couldn't get the book's files from the server.")
        tapText("Close")
    }
}
