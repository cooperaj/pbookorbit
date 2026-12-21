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
        compare(changes("POST", "/9/books").length, 1)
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
        compare(changes("POST", "/11/books").length, 1)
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

    // Offline the hearts are as last known, and can't be changed
    function test_favouritesShowOffline() {
        favouriteDune()
        const id = bookRow("Dune").book.id
        reopen({offline: true, books: [{id: id, title: "Dune", authors: ["Frank Herbert"], formats: ["epub"],
                                        file: "Dune.epub"}]})

        expectHeart("Dune", true)
        holdBook("Dune")
        expectNoText("Remove from Favorites")
        tapText("Book info")
        verify(!find("favouriteButton", find("bookInfoPage")).visible)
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
