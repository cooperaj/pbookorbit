import QtQuick
import "units.js" as Units
import "books.js" as Books

// Adds a book to one of the user's collections, like the system library's: a field to name a
// new one, and the user's own below it, ticked if the book is in them (see FormDialog).
// Tapping one adds the book and closes the dialog; a ticked one just closes it. The dialog
// grows with the list until it nears the top, and then the list scrolls.
//
// ask() opens it once the collections are in, or without them if they're slow. added() says
// the book is in a collection, once the dialog has closed.
FormDialog {
    id: dialog
    // The book's list entry
    property var book: ({})
    property var collections: []
    // The collection being added to
    property var chosen: null

    signal added(var book, var collection)

    function ask(newBook) {
        book = newBook
        collections = []
        chosen = null
        asking = true
        openTimer.restart()
        // Any of its editions counts as the book
        bookOrbit.collections.findChoices(Books.recordIds(newBook))
    }

    // Before it closes for another reason, such as signing out
    function cancel() {
        asking = false
        openTimer.stop()
        close()
    }

    property bool asking: false
    function open() {
        openTimer.stop()
        if (asking)
            show("", false)
        asking = false
    }

    function add(collection) {
        if (waiting)
            return
        if (collection.hasBook) {
            close()
            return
        }
        error = ""
        waiting = true
        send(collection)
    }

    function send(collection) {
        chosen = collection
        bookOrbit.collections.addBook(collection, book.id)
    }

    // The collections usually come first, so the dialog opens at its full height
    Timer {
        id: openTimer
        interval: 700
        onTriggered: dialog.open()
    }

    heading: qsTr("Add to collection", "@AddToShelf")
    placeholder: qsTr("New Collection name", "@NewCollectionName")
    // Lower than a NameDialog, as in the system library
    bottomRatio: 0.552
    onAccepted: (name) => {
        chosen = null
        bookOrbit.collections.create(name)
    }

    Connections {
        target: bookOrbit.collections
        enabled: dialog.asking || dialog.visible
        function onChoicesFound(collections) {
            dialog.collections = collections
            dialog.open()
        }
        function onChoicesFailed(message) {
            dialog.open()
            dialog.error = message
        }
    }
    Connections {
        target: bookOrbit.collections
        enabled: dialog.waiting
        function onChangeDone(change, collection) {
            if (change === "create") {
                // Listed now, so it can be tapped if adding the book fails
                dialog.clearText()
                dialog.collections = [collection].concat(dialog.collections)
                dialog.send(collection)
            } else if (change === "addBook" && collection.id === dialog.chosen.id) {
                dialog.close()
                dialog.added(dialog.book, dialog.chosen)
            }
        }
        function onChangeFailed(change, status, message) {
            if (change === "create" || change === "addBook")
                dialog.fail(status === 409 ? qsTr("Collection with this name already exists", "@ShelfAlreadyExists")
                                           : message)
        }
    }

    readonly property int rowHeight: Units.dp(50)
    contentHeight: collections.length === 0 ? Units.dp(19)
                   : Math.min(collections.length * rowHeight, contentSpace - Units.dp(7)) + Units.dp(7)

    // As wide as the field, with the scrollbar beside it
    Item {
        x: dialog.fieldInset
        width: parent.width - 2 * x + Units.dp(11)
        height: Math.max(0, parent.height - Units.dp(7))
        visible: dialog.collections.length > 0

        ListView {
            id: rows
            objectName: "collectionChoices"
            width: parent.width - Units.dp(11)
            height: parent.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: dialog.collections
            A2Scrolling { target: rows }

            delegate: PressableRow {
                id: choice
                required property var modelData
                required property int index
                width: rows.width
                height: dialog.rowHeight
                showSeparator: index < rows.count - 1
                lineColor: "#7f7f7f"
                onClicked: dialog.add(modelData)

                StyledText {
                    x: Units.dp(11)
                    width: tick.x - x
                    anchors.verticalCenter: parent.verticalCenter
                    text: choice.modelData.name
                    color: choice.foreground
                    size: Units.body
                    elide: Text.ElideRight
                }
                ThemeIcon {
                    id: tick
                    objectName: "tick"
                    anchors.right: parent.right
                    anchors.rightMargin: Units.dp(17)
                    anchors.verticalCenter: parent.verticalCenter
                    visible: choice.modelData.hasBook === true
                    name: "sync_status_done"
                    inverted: choice.pressed
                }
            }
        }
        ListScrollbar {
            list: rows
        }
    }
}
