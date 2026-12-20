import QtQuick
import "books.js" as Books

// A list row's editions: its own record and the editions BookOrbit links it to in the row's
// library (book.editionIds, see bookrecords::row). Their order and labels come from the
// row's own details, and each edition's files from its own, fetched through
// bookOrbit.details once each, when first asked for.
QtObject {
    id: model

    // The row
    property var book: ({})
    // Details by book id, as they arrive, whoever asked for them
    property var detailsById: ({})
    // The ids asked for, so none is asked for twice
    property var requested: ({})

    readonly property var ownDetails: detailsById[book.id]
    // Whether the editions are known: the row's own details are in
    readonly property bool ready: ownDetails !== undefined
    // The row's editions in BookOrbit's order (see Books.editions()), or empty until ready
    // and for a book with no other editions
    readonly property var editions: {
        if (!ready)
            return []
        const ids = book.editionIds || [book.id]
        return Books.editions(ownDetails, f => bookOrbit.isAudioFormat(f))
                    .filter(e => ids.indexOf(e.bookId) >= 0)
    }

    // A new row forgets the last one's details
    onBookChanged: {
        detailsById = {}
        requested = {}
    }

    // Asks for an edition's details, unless they're in or on their way
    function load(bookId) {
        if (bookId === undefined || detailsById[bookId] !== undefined || requested[bookId])
            return
        const asked = Object.assign({}, requested)
        asked[bookId] = true
        requested = asked
        bookOrbit.details.loadBook(bookId)
    }

    // Asks for the row's own details, which put its editions in order
    function loadEditions() {
        load(book.id)
    }

    // A kind's editions ("ebook" or "audiobook"), in BookOrbit's order
    function editionsOf(kind) {
        return editions.filter(e => e.kinds.indexOf(kind) >= 0)
    }

    // The edition a kind starts on (see Books.startingEdition()), or undefined
    function startingEdition(kind) {
        return Books.startingEdition(editions, kind, book.id, downloads)
    }

    // An edition as a list row: the row itself for its own record, else one from the
    // edition's details, or null until they arrive
    function entry(bookId) {
        if (bookId === book.id)
            return book
        const details = detailsById[bookId]
        return details === undefined ? null : bookOrbit.bookRow(details)
    }

    // An edition's version of a kind, {bookId, fileId, format, sizeBytes, kind, book}, or
    // null until its files are known or if it has none of that kind
    function version(bookId, kind) {
        const row = entry(bookId)
        if (row === null)
            return null
        return (row.variants || []).find(v => v.bookId === bookId && v.kind === kind
                                              && v.fileId !== undefined) || null
    }

    readonly property Connections detailsArrive: Connections {
        target: bookOrbit.details
        function onBookDetails(bookId, details) {
            const ids = model.book.editionIds || [model.book.id]
            if (ids.indexOf(bookId) < 0 || details === undefined || Object.keys(details).length === 0)
                return
            const loaded = Object.assign({}, model.detailsById)
            loaded[bookId] = details
            model.detailsById = loaded
        }
    }
}
