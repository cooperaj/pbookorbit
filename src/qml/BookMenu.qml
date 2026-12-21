import QtQuick
import "books.js" as Books

// A book's menu (see RowMenu), modelled on the system library's.
//
// Items: Book info, Add to collection (online), Remove from collection (online, in one of
// the user's own), Add to or Remove from Favorites (online), All books of author, All books
// of series (if in one), Delete (if on the device) and Open with, which expands in place to
// list the system's apps for the format. The system menu also has Mark as read and Select.
RowMenu {
    id: bookMenu
    // The book's list entry
    property var book: ({})
    // The user's own collection whose books the list shows, or -1
    property int collectionId: -1

    // open(), for a row in a collection's list
    function openInCollection(row, id) {
        open(row)
        collectionId = id
    }

    signal infoChosen(var book)
    // field is "author" or "series", values the names to match
    signal booksOfChosen(string field, var values)
    signal addToCollectionChosen(var book)
    signal removeFromCollectionChosen(var book, int collectionId)
    signal deleteChosen(var book)
    // target as in openWithTarget, app one of its apps
    signal openWithChosen(var target, var app)

    onOpening: {
        book = shownRow.book
        openWithItem.expanded = false
    }

    readonly property bool onDevice: downloads.revision >= 0
                                     && Books.recordOnDevice(book, downloads) !== undefined
    readonly property bool favourite: bookOrbit.favourites.revision >= 0
                                      && bookOrbit.favourites.hasAny(Books.recordIds(book))
    readonly property var authors: book.authors || []
    readonly property string series: book.seriesName || ""

    // What Open with opens (see Books.openWithTarget)
    readonly property var openWithTarget: downloads.revision < 0 ? null : Books.openWithTarget(book, downloads)

    PopupMenuItem {
        objectName: "bookInfo"
        icon: "info"
        text: qsTr("Book info", "@BookInfo")
        onClicked: {
            bookMenu.close()
            bookMenu.infoChosen(bookMenu.book)
        }
    }
    PopupMenuItem {
        objectName: "addToCollection"
        visible: bookOrbit.session.online
        icon: "e3_menu_add_to_shelf"
        text: qsTr("Add to collection", "@AddToShelf")
        onClicked: {
            bookMenu.close()
            bookMenu.addToCollectionChosen(bookMenu.book)
        }
    }
    PopupMenuItem {
        objectName: "removeFromCollection"
        // Remove from Favorites does it for that collection
        visible: bookOrbit.session.online && bookMenu.collectionId >= 0
                 && bookMenu.collectionId !== bookOrbit.favourites.collectionId
        icon: "remove"
        text: qsTr("Remove from collection", "@RemoveFromShelf")
        onClicked: {
            bookMenu.close()
            bookMenu.removeFromCollectionChosen(bookMenu.book, bookMenu.collectionId)
        }
    }
    PopupMenuItem {
        objectName: "favourite"
        visible: bookOrbit.session.online
        icon: bookMenu.favourite ? "remove_from_favorites" : "sort_by_favorite"
        text: bookMenu.favourite ? qsTr("Remove from Favorites", "@RemoveFromFavorites")
                                 : qsTr("Add to Favorites", "@AddToFavorite")
        onClicked: {
            bookMenu.close()
            bookOrbit.favourites.toggle(Books.recordIds(bookMenu.book), bookMenu.book.id)
        }
    }
    PopupMenuItem {
        objectName: "authorBooks"
        visible: bookMenu.authors.length > 0
        icon: "search"
        text: qsTr("All books of author", "@AllBooksByAuthor")
        onClicked: {
            bookMenu.close()
            bookMenu.booksOfChosen("author", bookMenu.authors)
        }
    }
    PopupMenuItem {
        objectName: "seriesBooks"
        visible: bookMenu.series !== ""
        icon: "search"
        text: qsTr("All books of series", "@AllBooksBySeria")
        onClicked: {
            bookMenu.close()
            bookMenu.booksOfChosen("series", [bookMenu.series])
        }
    }
    PopupMenuItem {
        objectName: "deleteBook"
        visible: bookMenu.onDevice
        icon: "trash"
        text: qsTr("Delete", "@Delete")
        onClicked: {
            bookMenu.close()
            bookMenu.deleteChosen(bookMenu.book)
        }
    }
    OpenWithItem {
        id: openWithItem
        target: bookMenu.openWithTarget
    }
    Repeater {
        model: openWithItem.apps
        PopupMenuItem {
            required property var modelData
            objectName: modelData.name
            subItem: true
            text: modelData.name
            onClicked: {
                const target = bookMenu.openWithTarget
                const app = modelData
                bookMenu.close()
                bookMenu.openWithChosen(target, app)
            }
        }
    }
}
