import QtQuick
import "units.js" as Units
import "books.js" as Books

// One book in the list (see ListRow): cover, then title, authors, and a line with reading
// status and series. Formats show at the right of the author line (those of every edition
// the row stands for), in a pill if on the device. A favourite has a heart, whichever of its
// editions it is.
//
// Tapping sends clicked(). Holding sends held() for the book menu.
ListRow {
    id: row
    property var book
    // Formats of this book's downloads still on the device, e.g. ["epub"]. revision
    // re-checks when a download arrives.
    formatsOnDevice: book.loaded !== true || downloads.revision < 0 ? [] : Books.formatsOnDevice(book, downloads)

    favourite: bookOrbit.favourites.revision >= 0 && bookOrbit.favourites.hasAny(Books.recordIds(book))

    title: book.title
    subtitle: book.authors.join(", ")
    details: [book.statusText, book.seriesText]
    formats: book.formats || []
    sectionStart: book.sectionStart
    sectionLabel: book.sectionLabel
    tappable: book.loaded === true
    holdable: true

    picture: Cover {
        anchors.fill: parent
        book: row.book
    }
}
