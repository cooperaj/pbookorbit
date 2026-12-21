import QtQuick
import "../helpers"

// Putting books in collections and taking them out, from a book's menu. Add to collection
// lists the user's own collections, with a tick on those the book is in, under a field to
// name a new one. Remove from collection is in the menu of a book in one of their own.
AppTestCase {
    name: "CollectingBooks"

    readonly property string collections: "/api/v1/collections"
    readonly property var spaceOpera: ({id: 1, name: "Space Opera", bookCount: 1, isOwner: true})
    readonly property var classics: ({id: 2, name: "Classics", bookCount: 3, isOwner: true})
    // Three records, two books: Dune, and Project Hail Mary with an audiobook edition (7)
    readonly property string classicsBooks: "collections/2-books.json"

    function serveChoices(list) {
        fakeServer.respondJson("POST", collections + "/membership", 201, list)
    }

    function serveClassics(owner) {
        fakeServer.respondJson("GET", collections, 200, [Object.assign({}, classics, {isOwner: owner})])
        fakeServer.respond("POST", collections + "/2/books/query", 200, classicsBooks)
        fakeServer.respond("POST", collections + "/2/books/jump-buckets", 200, "collections/2-jump-buckets.json")
    }

    function openClassics(owner) {
        serveClassics(owner)
        openLibrary()
        bookRow("Dune")
        tap("CollectionsTab")
        mouseClick(groupRow("collectionsPage", "Classics"))
        bookRow("Project Hail Mary", "booksOfList")
    }

    // Holds the row for real, as which menu it gets depends on the list
    function reallyHoldBook(title, listName) {
        const row = bookRow(title, listName)
        mousePress(row)
        tryVerify(() => find("bookMenu").visible, 5000, "the menu opens")
        mouseRelease(row)
    }

    function dialog() {
        return find("addToCollectionDialog")
    }

    function ticks() {
        const list = find("collectionChoices", dialog())
        const ticked = []
        for (let i = 0; i < list.count; i++) {
            if (find("tick", list.itemAtIndex(i)).visible)
                ticked.push(list.model[i].name)
        }
        return ticked.join(", ")
    }

    function test_aUserCanAddABookToACollection() {
        openLibrary()
        serveChoices([Object.assign({}, spaceOpera, {memberCount: 0}), Object.assign({}, classics, {memberCount: 1})])

        holdBook("Dune")
        tapText("Add to collection")
        expectText("Space Opera")
        compare(ticks(), "Classics", "the one it's in already")
        verify(!keyboard.visible, "not until naming a new one")
        fakeServer.respondJson("POST", collections + "/1/books", 201, spaceOpera)
        tapText("Space Opera")

        expectText("Book Dune was added to the Collection Space Opera")
        verify(!dialog().visible)
        compare(fakeServer.requestsTo("POST", collections + "/1/books")[0].body, {bookIds: [bookRow("Dune").book.id]})
        // It goes by itself
        expectNoText("Book Dune was added to the Collection Space Opera")
    }

    function test_choosingACollectionItsInAlreadyChangesNothing() {
        openLibrary()
        serveChoices([spaceOpera, Object.assign({}, classics, {memberCount: 1})])
        holdBook("Dune")
        tapText("Add to collection")

        tapText("Classics")

        tryVerify(() => !dialog().visible, 5000)
        compare(fakeServer.requestsTo("POST", collections + "/2/books").length, 0)
    }

    function test_aUserCanAddABookToANewCollection() {
        openLibrary()
        serveChoices([classics])
        holdBook("Dune")
        tapText("Add to collection")
        expectText("Classics")

        tap("formField", dialog())
        verify(keyboard.visible)
        for (const c of "Sand")
            keyClick(c)
        fakeServer.respondJson("POST", collections, 201, {id: 7, name: "Sand", bookCount: 0, isOwner: true})
        fakeServer.respondJson("POST", collections + "/7/books", 201, {id: 7})
        keyClick(Qt.Key_Return)

        expectText("Book Dune was added to the Collection Sand")
        verify(!keyboard.visible)
        compare(fakeServer.requestsTo("POST", collections)[0].body.name, "Sand")
        compare(fakeServer.requestsTo("POST", collections + "/7/books").length, 1)
    }

    function test_aFailedAddCanBeTriedAgain() {
        openLibrary()
        serveChoices([classics, spaceOpera])
        holdBook("Dune")
        tapText("Add to collection")
        fakeServer.respondJson("POST", collections + "/1/books", 500, {message: "Database is busy"})
        tapText("Space Opera")

        expectText(/^Database is busy/)
        fakeServer.respondJson("POST", collections + "/1/books", 201, spaceOpera)
        tapText("Space Opera")

        expectText("Book Dune was added to the Collection Space Opera")
    }

    // The dialog grows with the list, then stops short of the top and the list scrolls
    function test_manyCollectionsScroll() {
        openLibrary()
        serveChoices(Array.from({length: 30}, (_, i) => ({id: 101 + i, name: "Shelf " + (101 + i), memberCount: 0})))
        holdBook("Dune")
        tapText("Add to collection")
        expectText("Shelf 101")

        const panel = find("formPanel", dialog())
        const list = find("collectionChoices", dialog())
        waitForRendering(list)
        verify(panel.y > 0, "on the screen")
        verify(list.height < list.contentHeight)
        list.positionViewAtEnd()
        fakeServer.respondJson("POST", collections + "/130/books", 201, {id: 130})
        tapText("Shelf 130")

        expectText("Book Dune was added to the Collection Shelf 130")
    }

    // Added while online, the book is in the collection offline too, though its books
    // haven't been looked up
    function test_anAddedBookIsInTheCollectionOffline() {
        openLibrary()
        serveChoices([classics, spaceOpera])
        holdBook("Dune")
        tapText("Add to collection")
        const id = bookRow("Dune").book.id
        fakeServer.respondJson("POST", collections + "/1/books", 201, spaceOpera)
        tapText("Space Opera")
        expectText("Book Dune was added to the Collection Space Opera")

        reopen({offline: true, books: [{id: id, title: "Dune", authors: ["Frank Herbert"], formats: ["epub"],
                                        file: "Dune.epub"}]})
        tap("CollectionsTab")

        tryVerify(() => groupRows("collectionsPage") === "Space Opera (1)", 5000, groupRows("collectionsPage"))
        // Nor can it be put in another
        tap("LibraryTab")
        holdBook("Dune")
        expectNoText("Add to collection")
    }

    // Every edition goes, or the book would stay in the list
    function test_aUserCanRemoveABookFromACollection() {
        openClassics(true)
        const kept = bookRow("Dune", "booksOfList").book

        reallyHoldBook("Project Hail Mary", "booksOfList")
        fakeServer.respondJson("DELETE", collections + "/2/books", 200, classics)
        fakeServer.respond("POST", collections + "/2/books/query", 200, "collections/1-books.json")
        tapText("Remove from collection")

        expectNoText("Project Hail Mary")
        const ids = Array.from(fakeServer.requestsTo("DELETE", collections + "/2/books")[0].body.bookIds).sort()
        compare(ids, [5, 7])
        verify(ids.indexOf(kept.id) < 0)
    }

    function test_aFailedRemovalSaysWhy() {
        openClassics(true)
        reallyHoldBook("Project Hail Mary", "booksOfList")
        fakeServer.respondJson("DELETE", collections + "/2/books", 500, {message: "Database is busy"})

        tapText("Remove from collection")

        expectText(/^Database is busy/)
        tapText("Close")
        bookRow("Project Hail Mary", "booksOfList")
    }

    function test_booksCantBeRemovedFromAnothersCollection() {
        openClassics(false)

        reallyHoldBook("Project Hail Mary", "booksOfList")

        expectText("Add to collection")
        expectNoText("Remove from collection")
    }
}
