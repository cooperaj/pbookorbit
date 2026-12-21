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
    // Whether a request for one of them failed, with nothing saved to show instead
    property bool failed: false

    readonly property var ownDetails: detailsById[book.id]
    // Whether the editions are known: the row's own details are in
    readonly property bool ready: ownDetails !== undefined
    // Every edition of the work in BookOrbit's order (see bookrecords::editions()), in any
    // library, or empty until ready and for a book with no other editions
    readonly property var allEditions: ready ? bookOrbit.editions(ownDetails) : []
    // The row's editions among them, those in its library
    readonly property var editions: {
        const ids = book.editionIds || [book.id]
        return allEditions.filter(e => ids.indexOf(e.bookId) >= 0)
    }

    // Forgets the details, for a row shown again or another row
    function reset() {
        detailsById = {}
        requested = {}
        failed = false
    }

    // Asks for an edition's details, unless they're in or on their way
    function load(bookId) {
        if (bookId === undefined || bookId < 0 || detailsById[bookId] !== undefined || requested[bookId])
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

    // An edition's label (see bookrecords::editions()), or "" until the editions are known
    function label(bookId) {
        return (editions.find(e => e.bookId === bookId) || {label: ""}).label
    }

    // A kind's editions ("ebook" or "audiobook"), in BookOrbit's order
    function editionsOf(kind) {
        return editions.filter(e => e.kinds.indexOf(kind) >= 0)
    }

    // The edition a kind starts on (see Books.startingEdition()), or undefined
    function startingEdition(kind) {
        return Books.startingEdition(editions, kind, book.id, downloads)
    }

    // An edition as a list row: the row itself for its own record (or once they're in, one
    // from its details if the row has no file, as an Editions list's rows have none), else one
    // from the edition's details, else the stored record of a version of the row (offline),
    // or null until its details arrive
    function entry(bookId) {
        const details = detailsById[bookId]
        const fromDetails = details !== undefined && details.id === bookId
        if (bookId === book.id && (!fromDetails || (book.variants || []).some(v => v.fileId !== undefined)))
            return book
        if (fromDetails)
            return bookOrbit.bookRow(details)
        const variant = (book.variants || []).find(v => v.bookId === bookId && v.book)
        return variant ? variant.book : null
    }

    // An edition's version of a kind, {bookId, fileId, format, sizeBytes, kind, book}, from
    // the row's versions or the edition's details, or null until its files are known or if
    // it has none of that kind
    function version(bookId, kind) {
        const known = v => v.bookId === bookId && v.kind === kind && v.fileId !== undefined
        const own = (book.variants || []).find(known)
        if (own)
            return own
        const row = entry(bookId)
        return row === null ? null : (row.variants || []).find(known) || null
    }

    readonly property Connections detailsArrive: Connections {
        target: bookOrbit.details
        function onBookDetails(bookId, details) {
            const ids = model.book.editionIds || [model.book.id]
            if (ids.indexOf(bookId) < 0)
                return
            if (details === undefined || Object.keys(details).length === 0) {
                if (model.requested[bookId])
                    model.failed = true
                return
            }
            const loaded = Object.assign({}, model.detailsById)
            loaded[bookId] = details
            model.detailsById = loaded
        }
    }
}
