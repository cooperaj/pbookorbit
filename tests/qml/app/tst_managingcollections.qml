import QtQuick
import "../helpers"

// Making, renaming and deleting collections, from the New collection row at the top of the
// Collections tab and the menu that holding a collection opens. Changes are made on the
// server, so none are offered offline, nor on another user's public collection.
AppTestCase {
    name: "ManagingCollections"

    readonly property string collections: "/api/v1/collections"
    readonly property var spaceOpera: ({id: 1, name: "Space Opera", bookCount: 0, isOwner: true})
    readonly property var classics: ({id: 2, name: "Classics", bookCount: 0, isOwner: true})

    function serveCollections(list) {
        fakeServer.respondJson("GET", collections, 200, list)
    }

    function openCollections(list, options) {
        serveCollections(list || [spaceOpera, classics])
        openLibrary(undefined, undefined, options)
        bookRow("Dune")
        tap("CollectionsTab")
    }

    function expectRows(rows) {
        tryVerify(() => groupRows("collectionsPage") === rows, 5000, rows + ", not " + groupRows("collectionsPage"))
    }

    // As AppTestCase's holdBook()
    function holdCollection(name) {
        const menu = find("collectionMenu")
        menu.open(groupRow("collectionsPage", name))
        menu.show()
        verify(menu.visible, "the menu opens")
    }

    function typeName(name) {
        for (const c of name)
            keyClick(c)
    }

    function test_aUserCanMakeACollection() {
        openCollections()
        expectRows("Classics (0), Space Opera (0)")

        tapText("New collection")
        expectText("Create new collection")
        verify(keyboard.visible, "ready to type")
        const panel = find("formPanel", find("collectionNameDialog"))
        verify(panel.y + panel.height <= keyboard.rect.y, "clear of the keyboard")
        // Nothing to make without a name
        tapText("OK")
        typeName(" Murder ")
        const made = {id: 7, name: "Murder", bookCount: 0, isOwner: true}
        fakeServer.respondJson("POST", collections, 201, made)
        serveCollections([spaceOpera, classics, made])
        tapText("OK")

        expectRows("Classics (0), Murder (0), Space Opera (0)")
        expectNoText("Create new collection")
        verify(!keyboard.visible, "the keyboard goes")
        const requests = fakeServer.requestsTo("POST", collections)
        compare(requests.length, 1)
        compare(requests[0].body.name, "Murder")
        verify(requests[0].body.icon, "BookOrbit won't make one without an icon")
    }

    function test_theFirstCollectionCanBeMade() {
        openCollections([])
        expectText("No collections")

        tapText("New collection")
        typeName("Murder")
        fakeServer.respondJson("POST", collections, 201, {id: 7})
        serveCollections([{id: 7, name: "Murder", bookCount: 0, isOwner: true}])
        keyClick(Qt.Key_Return)

        expectRows("Murder (0)")
        expectNoText("No collections")
    }

    function test_aNameAlreadyUsedCanBeChanged() {
        openCollections()
        tapText("New collection")
        typeName("Classic")
        fakeServer.respondJson("POST", collections, 409, {message: "A collection with this name already exists"})
        tapText("OK")

        expectText("Collection with this name already exists")
        fakeServer.respondJson("POST", collections, 201, {id: 7})
        serveCollections([classics, {id: 7, name: "Classic2", bookCount: 0, isOwner: true}])
        tap("formField", find("collectionNameDialog"))
        keyClick(Qt.Key_End)
        typeName("2")
        tapText("OK")

        expectRows("Classic2 (0), Classics (0)")
        compare(fakeServer.requestsTo("POST", collections)[1].body.name, "Classic2")
    }

    function test_aUserCanRenameACollection() {
        openCollections()
        holdCollection("Space Opera")
        tapText("Rename")

        // The name is there to edit, not type again
        typeName("s")
        fakeServer.respondJson("PATCH", collections + "/1", 200, {id: 1})
        serveCollections([classics, Object.assign({}, spaceOpera, {name: "Space Operas"})])
        tapText("OK")

        expectRows("Classics (0), Space Operas (0)")
        compare(fakeServer.requestsTo("PATCH", collections + "/1")[0].body, {name: "Space Operas"})
    }

    function test_cancellingARenameChangesNothing() {
        openCollections()
        holdCollection("Space Opera")
        tapText("Rename")
        typeName("s")

        tapText("Cancel")

        expectNoText("Cancel")
        verify(!keyboard.visible)
        holdCollection("Space Opera")
        tapText("Rename")
        tap("closeButton", find("collectionNameDialog"))
        expectNoText("Cancel")
        expectRows("Classics (0), Space Opera (0)")
        compare(fakeServer.requestsTo("PATCH", collections + "/1").length, 0)
    }

    function test_aUserCanDeleteACollection() {
        openCollections()
        holdCollection("Space Opera")
        tapText("Delete")
        expectText(/^Are you sure you want to delete the collection Space Opera /)
        tapText("No")
        compare(fakeServer.requestsTo("DELETE", collections + "/1").length, 0, "not until sure")

        holdCollection("Space Opera")
        tapText("Delete")
        // BookOrbit's reply is empty
        fakeServer.respond("DELETE", collections + "/1", 204, "")
        serveCollections([classics])
        tapText("Yes")

        expectRows("Classics (0)")
        expectNoText("Yes")
        compare(fakeServer.requestsTo("DELETE", collections + "/1").length, 1)
    }

    function test_aFailedDeleteSaysWhy() {
        openCollections()
        holdCollection("Space Opera")
        tapText("Delete")
        fakeServer.respondJson("DELETE", collections + "/1", 500, {message: "Database is busy"})
        tapText("Yes")

        expectText("Couldn't delete Space Opera")
        expectText(/^Database is busy/)
        tapText("Close")
        expectNoText("Close")
        expectRows("Classics (0), Space Opera (0)")
    }

    // A real hold, which takes over a second. Another user's public collection still opens.
    function test_onlyTheUsersOwnCollectionsHaveAMenu() {
        openCollections([spaceOpera, Object.assign({}, classics, {isOwner: false})])
        const menu = find("collectionMenu")

        const own = groupRow("collectionsPage", "Space Opera")
        mousePress(own)
        tryVerify(() => menu.visible, 5000, "a menu on their own")
        mouseRelease(own)
        menu.close()

        const others = groupRow("collectionsPage", "Classics")
        mousePress(others)
        wait(1500)
        mouseRelease(others)
        verify(!menu.visible, "none on another's")
    }

    function test_offlineCollectionsCantBeChanged() {
        const dune = {id: 1, title: "Dune", authors: ["Frank Herbert"], formats: ["epub"], file: "Dune.epub"}
        fakeServer.respond("POST", collections + "/2/books/query", 200, "collections/2-books.json")
        openCollections([spaceOpera, Object.assign({}, classics, {bookCount: 3})])
        expectRows("Classics (2), Space Opera (0)")

        reopen({offline: true, books: [dune]})
        tap("CollectionsTab")

        expectRows("Classics (1)")
        expectNoText("New collection")
        const row = groupRow("collectionsPage", "Classics")
        mousePress(row)
        wait(1500)
        mouseRelease(row)
        verify(!find("collectionMenu").visible)
    }

    // Losing the connection takes New collection away, and getting it back brings it back,
    // with the collections straight under the sub-toolbar or the row
    function test_newCollectionComesAndGoesWithTheConnection() {
        fakeServer.respond("POST", collections + "/2/books/query", 200, "collections/2-books.json")
        openCollections([spaceOpera, Object.assign({}, classics, {bookCount: 3})],
                        {books: [{id: 1, title: "Dune", authors: ["Frank Herbert"], formats: ["epub"], file: "Dune.epub"}]})
        expectRows("Classics (2), Space Opera (0)")
        const page = find("collectionsPage")
        const top = (item) => item.mapToItem(page, 0, 0).y
        const newTop = top(find("newCollection"))
        const rowTop = top(groupRow("collectionsPage", "Classics"))
        verify(rowTop > newTop)

        testApp.offline = true
        tap("LibraryTab")
        tap("CollectionsTab")

        expectRows("Classics (1)")
        expectNoText("New collection")
        tryVerify(() => top(groupRow("collectionsPage", "Classics")) === newTop, 5000, "no gap in its place")

        testApp.offline = false
        tap("menuButton")
        tap("reconnect")

        expectRows("Classics (2), Space Opera (0)")
        expectText("New collection")
        tryVerify(() => top(find("newCollection")) === newTop, 5000, "back where it was")
        compare(top(groupRow("collectionsPage", "Classics")), rowTop)
    }
}
