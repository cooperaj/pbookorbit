import QtQuick
import "units.js" as Units
import "books.js" as Books
import "format.js" as Format

// Offers to download a book that isn't on the device, shows progress, then opens it (in the
// app picked from Open with, if that's where it came from). Asks which version for books
// with an ebook and an audiobook. Says how much space the device has, and won't download a
// version that doesn't fit.
//
// A version still to be looked up (another edition's, see bookrecords::row) is filled in
// from its edition's details as the dialog opens: the kind's first edition in BookOrbit's
// order, which takes the row's own details first when the kind has several. Its size shows
// once they arrive, and a press before then waits for them. Where a kind has several
// editions, the dialog names the one it offers.
SystemDialog {
    id: dialog
    // The book on offer, as a list entry
    property var book: ({})
    // Versions to choose from, as given: [{bookId, fileId, format, sizeBytes, kind, book}],
    // or {kind, format, bookId, editionIds} for one still to be looked up
    property var options: []
    // The same, each filled in once its edition's details arrive
    readonly property var offers: options.map(o => o.fileId !== undefined ? o
                                                   : editions.version(editionOf(o), o.kind) || o)
    // An option pressed before it was filled in, by index, or -1
    property int waitingIndex: -1
    // The version downloading, or last attempted, by its index in options. Kept as an index
    // because QML gives a new wrapper each time an object is read from a var array, so
    // options.indexOf(chosen) wouldn't find it.
    property int chosenIndex: -1
    readonly property var chosen: chosenIndex >= 0 ? offers[chosenIndex] : null
    readonly property bool hasFile: options.length > 0
    readonly property bool downloading: chosen !== null && downloads.bookId === chosen.bookId
    // Set when a download fails, until the next attempt
    property string error: ""
    // App to open it in, {app, name} from downloads.appsFor(), or null for the default
    property var app: null
    // Bytes free on the device when the dialog opened, or -1 if unknown
    property real freeBytes: -1
    // The chosen version is bigger than the space left
    readonly property bool tooBig: chosen !== null && !downloading && !fits(chosen)

    // format is the downloaded file's
    signal opened(int bookId, string format, var app)

    icon: error !== "" || !hasFile || tooBig ? "icon_error" : "icon_question"
    percent: downloading ? downloads.percent : -1
    onPressed: (action) => press(action)

    // The versions to offer, or all the book's (see Books.versions)
    function show(newBook, versions, newApp) {
        book = newBook
        app = newApp || null
        // Cleared first, so it never points past the end of the new list
        chosenIndex = -1
        waitingIndex = -1
        editions.reset()
        editions.book = newBook
        options = versions && versions.length > 0 ? versions : Books.versions(newBook, downloads)
        chosenIndex = options.length === 1 ? 0 : -1
        error = ""
        freeBytes = downloads.freeSpace()
        visible = true
        lookUp()
    }

    // The edition an option still to be looked up comes from, or -1 until the row's details
    // put the kind's editions in order
    function editionOf(option) {
        if (option.editionIds.length === 1)
            return option.editionIds[0]
        const first = editions.startingEdition(option.kind)
        return first ? first.bookId : -1
    }

    // Asks for the details the options still to be looked up need
    function lookUp() {
        for (const option of options) {
            if (option.fileId !== undefined)
                continue
            const id = editionOf(option)
            if (id >= 0)
                editions.load(id)
            else
                editions.loadEditions()
        }
    }

    BookEditions {
        id: editions
        // Once editionOf() has caught up with the editions
        onReadyChanged: Qt.callLater(dialog.lookUp)
    }

    // A press that waited goes ahead once its option is filled in
    onOffersChanged: {
        if (waitingIndex >= 0 && offers[waitingIndex].fileId !== undefined) {
            const index = waitingIndex
            waitingIndex = -1
            press(index)
        }
    }

    function close() {
        if (downloading)
            downloads.cancel()
        visible = false
    }

    // "EPUB, 1.9 MB", or "Scott Brick, M4B, 476.8 MB" where the kind has several editions.
    // Just the format until its size is known.
    function fileText(option) {
        const id = option.fileId !== undefined ? option.bookId : editionOf(option)
        const label = editions.editionsOf(option.kind).length > 1 ? editions.label(id) : ""
        return (label ? label + ", " : "") + option.format.toUpperCase()
               + (option.fileId !== undefined ? ", " + Format.fileSize(option.sizeBytes || 0) : "")
    }

    // Unknown sizes and free space count as fitting
    function fits(option) {
        return freeBytes < 0 || !option.sizeBytes || option.sizeBytes <= freeBytes
    }

    // A line of its own under the question: "3.2 GB free"
    readonly property string freeText: freeBytes < 0 ? "" : "\n\n" + qsTr("%1 free").arg(Format.fileSize(freeBytes))

    function folderOf(option) {
        return option.book ? downloads.fileToDownload(option.book, option.fileId).folder : ""
    }

    heading: book.title || ""
    message: {
        if (error !== "")
            return error
        if (editions.failed)
            return qsTr("Couldn't get the book's files from the server.")
        if (!hasFile)
            return qsTr("This book has no file to download.")
        if (downloading)
            return qsTr("Downloading %1…  %2").arg(fileText(chosen)).arg(Format.percent(downloads.percent))
        if (tooBig)
            return qsTr("%1 won't fit in the %2 folder.").arg(fileText(chosen)).arg(folderOf(chosen)) + freeText
        // A choice is of the ebook and the audiobook, in that order. Briefly one option
        // while show() changes them.
        if (chosen === null)
            return offers.length < 2 ? ""
                 : qsTr("Download the ebook (%1) or the audiobook (%2) and open it?")
                       .arg(fileText(offers[0])).arg(fileText(offers[1])) + freeText
        // Its folder isn't known until its details arrive
        if (chosen.fileId === undefined)
            return qsTr("Download %1 and open it?").arg(fileText(chosen)) + freeText
        if (app)
            return qsTr("Download %1 to the %2 folder and open it in %3?")
                       .arg(fileText(chosen)).arg(folderOf(chosen)).arg(app.name) + freeText
        return qsTr("Download %1 to the %2 folder and open it?").arg(fileText(chosen)).arg(folderOf(chosen)) + freeText
    }

    // Buttons left to right, as [label, action]; an option's index downloads it
    buttons: downloading ? [[qsTr("Cancel", "@Cancel"), "close"]]
             : !hasFile || tooBig || editions.failed ? [[qsTr("Close", "@Close"), "close"]]
             : error !== "" ? [[qsTr("Cancel", "@Cancel"), "close"], [qsTr("Try again", "@TryAgain"), chosenIndex]]
             : chosen === null ? [[qsTr("Cancel", "@Cancel"), "close"]].concat(options.map((o, i) => [Books.kindName(o.kind), i]))
             : [[qsTr("Cancel", "@Cancel"), "close"], [qsTr("Download", "@Download"), 0]]

    function press(action) {
        if (action === "close") {
            close()
            return
        }
        error = ""
        if (offers[action].fileId === undefined) {
            waitingIndex = action
            return
        }
        chosenIndex = action
        if (fits(chosen))
            downloads.download(chosen.book, chosen.fileId)
    }

    Connections {
        target: downloads
        function onDownloaded(bookId) {
            if (!dialog.visible || dialog.chosen === null || bookId !== dialog.chosen.bookId)
                return
            dialog.visible = false
            dialog.opened(bookId, dialog.chosen.format, dialog.app)
        }
        function onChanged() {
            // This book's download ended without the file arriving
            if (dialog.visible && downloads.bookId === -1 && downloads.error !== "")
                dialog.error = downloads.error
        }
    }

    messageGap: Units.dp(6)

    // Under the title
    SystemDialog.DialogText {
        visible: text !== ""
        text: (dialog.book.authors || []).join(", ")
    }
}
