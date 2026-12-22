import QtQuick
import "../helpers"

// Marking favourite books, from a book's menu or the heart on its info page. BookOrbit has
// no favourites, so they're kept in a collection named Favorites, which the app makes for
// the first and deletes with the last, unless it was there already.
AppTestCase {
    name: "Favourites"

    readonly property string collections: "/api/v1/collections"
    readonly property var classics: ({id: 2, name: "Classics", icon: "Library", bookCount: 3, isOwner: true})
    readonly property var favorites: ({id: 9, name: "Favorites", icon: "Heart", bookCount: 1, isOwner: true})

    function withCount(collection, count) {
        return Object.assign({}, collection, {bookCount: count})
    }

    // The server has the user's Favorites, with these books
    function serveFavorites(books) {
        fakeServer.respondJson("GET", collections, 200, [classics, withCount(favorites, books.length)])
        fakeServer.respondJson("POST", collections + "/9/books/query", 200, {items: books, total: books.length})
    }

    // The server has none, and makes one when asked
    function serveNoFavorites() {
        fakeServer.respondJson("GET", collections, 200, [classics])
        fakeServer.respondJson("POST", collections, 201, withCount(favorites, 0))
        fakeServer.respondJson("POST", collections + "/9/books", 201, favorites)
    }

    function hasHeart(title, listName) {
        return find("heart", bookRow(title, listName)).visible
    }

    function expectHeart(title, on) {
        tryVerify(() => hasHeart(title) === on, 5000, title + (on ? " has" : " has no") + " heart")
    }

    function infoHeart() {
        return find("favouriteButton", find("bookInfoPage")).icon
    }

    function changes(method, path) {
        return fakeServer.requestsTo(method, collections + path)
    }

    // Makes Dune the first favourite
    function favouriteDune() {
        serveNoFavorites()
        openLibrary()
        holdBook("Dune")
        tapText("Add to Favorites")
        expectHeart("Dune", true)
        // It shows before the server has it
        tryVerify(() => changes("POST", "/9/books").length === 1, 5000, "it's sent")
    }

    function test_theFirstFavouriteMakesTheCollectionAndTheLastDeletesIt() {
        favouriteDune()

        const id = bookRow("Dune").book.id
        compare(changes("POST", "")[0].body, {name: "Favorites", icon: "Heart", isPublic: false})
        compare(changes("POST", "/9/books")[0].body, {bookIds: [id]})

        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 0))
        fakeServer.respond("DELETE", collections + "/9", 204)
        holdBook("Dune")
        tapText("Remove from Favorites")

        expectHeart("Dune", false)
        tryVerify(() => changes("DELETE", "/9").length === 1, 5000, "the collection goes too")
    }

    // Remembered between runs of the app
    function test_theAppStillDeletesItsCollectionAfterReopening() {
        favouriteDune()
        serveFavorites([bookRow("Dune").book])
        reopen()
        expectHeart("Dune", true)

        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 0))
        fakeServer.respond("DELETE", collections + "/9", 204)
        holdBook("Dune")
        tapText("Remove from Favorites")

        expectHeart("Dune", false)
        tryVerify(() => changes("DELETE", "/9").length === 1, 5000, "the collection goes too")
    }

    function test_aCollectionTheUserMadeIsUsedAndKept() {
        serveFavorites([{id: 4242, title: "Elsewhere"}])
        fakeServer.respondJson("POST", collections + "/9/books", 201, withCount(favorites, 2))
        openLibrary()
        holdBook("Dune")
        tapText("Add to Favorites")
        expectHeart("Dune", true)
        compare(changes("POST", "").length, 0, "no second one is made")

        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 0))
        holdBook("Dune")
        tapText("Remove from Favorites")

        expectHeart("Dune", false)
        wait(300)
        compare(changes("DELETE", "/9").length, 0, "it isn't deleted")
    }

    // Another's public one isn't the user's
    function test_anothersFavoritesIsLeftAlone() {
        serveNoFavorites()
        fakeServer.respondJson("GET", collections, 200, [Object.assign({}, favorites, {id: 5, isOwner: false})])
        openLibrary()
        holdBook("Dune")
        tapText("Add to Favorites")

        expectHeart("Dune", true)
        tryVerify(() => changes("POST", "/9/books").length === 1)
        compare(changes("POST", "/5/books").length, 0)
    }

    function test_theHeartOnBookInfoMarksAFavourite() {
        serveNoFavorites()
        openLibrary()
        holdBook("Dune")
        tapText("Book info")
        compare(infoHeart(), "sort_by_favorite")
        waitForRendering(find("bookInfoPage"))

        tap("favouriteButton", find("bookInfoPage"))
        tryVerify(() => infoHeart() === "sort_by_favorite_painted", 5000, "the heart fills")

        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 0))
        fakeServer.respond("DELETE", collections + "/9", 204)
        tap("favouriteButton", find("bookInfoPage"))
        tryVerify(() => infoHeart() === "sort_by_favorite", 5000, "and empties")
    }

    // Deleted on another device since the app loaded it
    function test_aCollectionThatHasGoneIsMadeAgain() {
        serveFavorites([{id: 4242, title: "Elsewhere"}])
        openLibrary()
        tryVerify(() => changes("POST", "/9/books/query").length === 1)
        const again = Object.assign({}, favorites, {id: 11})
        fakeServer.respondJson("GET", collections, 200, [classics])
        fakeServer.respondJson("POST", collections + "/9/books", 404, {message: "Collection not found"})
        fakeServer.respondJson("POST", collections, 201, again)
        fakeServer.respondJson("POST", collections + "/11/books", 201, again)

        holdBook("Dune")
        tapText("Add to Favorites")

        expectHeart("Dune", true)
        tryVerify(() => changes("POST", "/11/books").length === 1)
        verify(hasHeart("Dune"))
    }

    function test_aFailedFavouriteSaysWhy() {
        serveNoFavorites()
        openLibrary()
        fakeServer.respondJson("POST", collections + "/9/books", 500, {message: "Database is busy"})
        holdBook("Dune")
        tapText("Add to Favorites")

        expectText(/^Database is busy/)
        tapText("Close")
        verify(!hasHeart("Dune"))
        // The collection is there now, so it isn't made twice
        fakeServer.respondJson("POST", collections + "/9/books", 201, favorites)
        holdBook("Dune")
        tapText("Add to Favorites")
        expectHeart("Dune", true)
        compare(changes("POST", "").length, 1)
    }

    // Starts with no network and these books downloaded, for a server that's there later.
    // Their ids aren't the server's library's, which would rename them.
    function openOffline() {
        openLibrary(undefined, undefined, {offline: true, books: [
            {id: 101, title: "Dune", authors: ["Frank Herbert"], formats: ["epub"], file: "Dune.epub"},
            {id: 102, title: "Emma", authors: ["Jane Austen"], formats: ["epub"], file: "Emma.epub"},
            {id: 103, title: "Ulysses", authors: ["James Joyce"], formats: ["epub"], file: "Ulysses.epub"},
        ]})
    }

    function favourite(title) {
        holdBook(title)
        tapText("Add to Favorites")
        expectHeart(title, true)
    }

    function unfavourite(title) {
        holdBook(title)
        tapText("Remove from Favorites")
        expectHeart(title, false)
    }

    function reconnect() {
        testApp.offline = false
        bookOrbit.session.goOnline()
        tryVerify(() => bookOrbit.session.online, 5000, "back online")
    }

    function addedBooks(id) {
        return changes("POST", "/" + id + "/books").map(request => request.body.bookIds[0])
    }

    // They wait on the device, even with the app closed, and the collection is made for them
    function test_favouritesMadeOfflineAreSentOnceBackOnline() {
        serveNoFavorites()
        openOffline()
        favourite("Emma")
        favourite("Ulysses")
        reopen({offline: true})
        expectHeart("Emma", true)
        expectHeart("Ulysses", true)
        compare(changes("POST", "").length, 0)

        reconnect()

        tryVerify(() => addedBooks(9).length === 2, 5000, "both are sent")
        compare(addedBooks(9), [102, 103])
        compare(changes("POST", "").length, 1, "one collection is made")
        wait(300)
        compare(addedBooks(9).length, 2, "each is sent once")
        verify(bookOrbit.favourites.hasAny([102]) && bookOrbit.favourites.hasAny([103]))
    }

    function test_aFavouriteUndoneOfflineSendsNothing() {
        serveNoFavorites()
        openOffline()
        favourite("Emma")
        unfavourite("Emma")

        reconnect()

        tryVerify(() => changes("GET", "").length === 1, 5000, "the favourites load")
        wait(300)
        compare(changes("POST", "").length, 0, "no collection is made")
    }

    // Made on another device meanwhile, with a book the app doesn't know of
    function test_offlineChangesJoinWhatTheServerHas() {
        serveFavorites([{id: 101, title: "Dune"}, {id: 102, title: "Emma"}])
        fakeServer.respondJson("POST", collections + "/9/books", 201, withCount(favorites, 3))
        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 2))
        openOffline()
        favourite("Emma")
        favourite("Ulysses")

        reconnect()

        tryVerify(() => addedBooks(9).length === 1, 5000, "the new one is sent")
        compare(addedBooks(9), [103], "Emma was there already")
        compare(changes("POST", "").length, 0, "no second collection is made")
        verify(bookOrbit.favourites.hasAny([101]), "the other device's shows")
    }

    // Offline, the Favorites list follows, and the removal is sent later
    function test_aFavouriteRemovedOfflineLeavesItsListAndIsSentLater() {
        openOffline()
        serveFavorites([{id: 102, title: "Emma"}, {id: 103, title: "Ulysses"}])
        reconnect()
        tryVerify(() => bookOrbit.favourites.hasAny([103]), 5000, "the favourites load")
        reopen({offline: true})
        tap("CollectionsTab")
        tryVerify(() => groupRows("collectionsPage") === "Favorites (2)", 5000, groupRows("collectionsPage"))
        mouseClick(groupRow("collectionsPage", "Favorites"))
        tryVerify(() => find("booksOfList").count === 2, 5000)

        holdBook("Ulysses", "booksOfList")
        tapText("Remove from Favorites")

        tryVerify(() => find("booksOfList").count === 1, 5000, "it leaves the list")
        tap("backButton", find("booksOfPage"))
        tryVerify(() => groupRows("collectionsPage") === "Favorites (1)", 5000, groupRows("collectionsPage"))
        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 1))
        reconnect()
        tryVerify(() => changes("DELETE", "/9/books").length === 1, 5000, "the removal is sent")
        compare(changes("DELETE", "/9/books")[0].body, {bookIds: [103]})
        // The collections load again after it
        wait(300)
        verify(!bookOrbit.favourites.hasAny([103]))
    }

    // BookOrbit refuses a book that's gone. The others still go.
    function test_aBookGoneFromTheServerDoesntStopTheOthers() {
        serveFavorites([{id: 4242, title: "Elsewhere"}])
        openOffline()
        fakeServer.respondJson("POST", collections + "/9/books", 201, withCount(favorites, 2))
        fakeServer.respondJson("POST", collections + "/9/books", 404, {message: "One or more books were not found"},
                               {bookIds: [102]})
        favourite("Emma")
        favourite("Ulysses")

        reconnect()

        tryVerify(() => addedBooks(9).includes(103), 5000, "the other is sent")
        verify(bookOrbit.favourites.hasAny([103]))
        verify(!bookOrbit.favourites.hasAny([102]), "the lost one is dropped")
        verify(!find("collectionNotice").visible, "with nothing said")
    }

    // Such as a proxy's reply while BookOrbit is down, which isn't about the books
    function test_favouritesWaitWhenTheyCantLoad() {
        serveNoFavorites()
        openOffline()
        favourite("Emma")
        fakeServer.respondJson("GET", collections, 404, {})
        reconnect()
        tryVerify(() => changes("GET", "").length === 1, 5000, "they're asked for")
        wait(300)
        compare(changes("POST", "").length, 0, "nothing is sent")

        serveNoFavorites()
        reopen()

        tryVerify(() => addedBooks(9).length === 1, 5000, "it's sent when the app next opens")
    }

    // The server fails, but may not next time
    function test_anOfflineFavouriteTheServerFailsOnIsKept() {
        serveNoFavorites()
        openOffline()
        fakeServer.respondJson("POST", collections + "/9/books", 500, {message: "Database is busy"})
        favourite("Emma")
        reconnect()
        tryVerify(() => addedBooks(9).length === 1, 5000, "it's tried")
        wait(300)
        compare(addedBooks(9).length, 1, "once")

        serveFavorites([])
        fakeServer.respondJson("POST", collections + "/9/books", 201, favorites)
        reopen()

        tryVerify(() => addedBooks(9).length === 2, 5000, "and again when the app next opens")
        verify(bookOrbit.favourites.hasAny([102]))
    }

    // A second tap while the first is on its way
    function test_changingItsMindWhileSending() {
        serveFavorites([{id: 4242, title: "Elsewhere"}])
        openLibrary()
        tryVerify(() => bookOrbit.favourites.hasAny([4242]), 5000)
        const id = bookRow("Dune").book.id
        fakeServer.respondJson("POST", collections + "/9/books", 201, withCount(favorites, 2))
        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 1))
        fakeServer.hold("POST", collections + "/9/books")
        favourite("Dune")
        unfavourite("Dune")
        compare(changes("DELETE", "/9/books").length, 0, "one at a time")

        fakeServer.release("POST", collections + "/9/books")

        tryVerify(() => changes("DELETE", "/9/books").length === 1, 5000, "the removal follows")
        compare(changes("DELETE", "/9/books")[0].body, {bookIds: [id]})
        verify(!hasHeart("Dune"))
    }

    // The heart on Book info works with no connection too
    function test_favouritesShowOffline() {
        favouriteDune()
        const id = bookRow("Dune").book.id
        reopen({offline: true, books: [{id: id, title: "Dune", authors: ["Frank Herbert"], formats: ["epub"],
                                        file: "Dune.epub"}]})

        expectHeart("Dune", true)
        holdBook("Dune")
        expectText("Remove from Favorites")
        tapText("Book info")
        waitForRendering(find("bookInfoPage"))
        compare(infoHeart(), "sort_by_favorite_painted")

        tap("favouriteButton", find("bookInfoPage"))
        compare(infoHeart(), "sort_by_favorite")
    }

    // An edition being a favourite makes the row one. Removing it takes every edition.
    function test_theLastFavouriteTakesItsListWithIt() {
        favouriteDune()
        fakeServer.respondJson("GET", collections, 200, [classics, favorites])
        fakeServer.respond("POST", collections + "/2/books/query", 200, "collections/2-books.json")
        fakeServer.respond("POST", collections + "/9/books/query", 200, "collections/2-books.json")
        fakeServer.respond("POST", collections + "/9/books/jump-buckets", 200, "collections/2-jump-buckets.json")
        tap("CollectionsTab")
        mouseClick(groupRow("collectionsPage", "Favorites"))
        tryVerify(() => hasHeart("Project Hail Mary", "booksOfList"), 5000)

        holdBook("Project Hail Mary", "booksOfList")
        expectNoText("Remove from collection")
        fakeServer.respondJson("DELETE", collections + "/9/books", 200, withCount(favorites, 0))
        fakeServer.respond("DELETE", collections + "/9", 204)
        fakeServer.respondJson("GET", collections, 200, [classics])
        tapText("Remove from Favorites")

        tryVerify(() => !find("booksOfPage").visible, 5000, "back to the collections")
        compare(Array.from(changes("DELETE", "/9/books")[0].body.bookIds).sort(), [5, 7])
        tryVerify(() => groupRows("collectionsPage") === "Classics (2)", 5000, groupRows("collectionsPage"))
    }

    // Its name is how it's found
    function test_favouritesCantBeRenamed() {
        serveFavorites([])
        openLibrary()
        tap("CollectionsTab")
        const row = groupRow("collectionsPage", "Favorites")
        mousePress(row)
        tryVerify(() => find("collectionMenu").visible, 5000, "the menu opens")
        mouseRelease(row)

        expectText("Delete")
        expectNoText("Rename")
    }
}
