import QtQuick
import "units.js" as Units
import "books.js" as Books
import "format.js" as Format

// A book's details, laid out like the system library's Book info page:
// cover on the left with title, author, series and file path beside it, then ADDED, SIZE
// and FORMAT. Author and series link to all their books, like the book menu's "All books
// of" items. Below that come the extra details from BookOrbit (published, pages or length,
// language, description), fetched on open and simply missing offline. The page scrolls when
// the description is long (see InfoPage).
//
// A book with an ebook and an audiobook has an AUDIOBOOK | EBOOK switch under the fields
// beside the cover. It starts on the kind on the device if only one is, else on the row's
// own (its ebook if it has both). Each kind starts on its starting edition (see
// BookEditions.startingEdition()), and everything under the header describes that edition. A book
// with other editions, in any library, has an Edition field under Series naming the one
// shown, which opens the list of them all, as Series opens the series' books.
//
// CHOOSE ACTION at the bottom opens a menu in the middle of the page, as on the system's
// page, for the chosen edition and kind: Download, Open with, Delete, and Open book where
// there's no Open with (audiobooks).
//
// Online, a heart above the fields says whether the book is a favourite, whichever of the
// row's editions it is. Tapping it adds the edition shown, or removes them all.
//
// The system's page also has Add to Collection in its menu.
InfoPage {
    id: page

    // The book's list entry
    property var book: ({})
    // The version described, "ebook" or "audiobook"
    property string kind: ""
    // The edition kept on, by book id, after acting on it, or -1 for the kind's starting one
    property int chosenEdition: -1

    readonly property alias menuOpen: actions.visible

    // Same as BookMenu's: field "author" or "series", and the names to match, or
    // "editions" and the book's id
    signal booksOfChosen(string field, var values)
    // The menu's actions, for the chosen edition and version. kind is "" if the book has
    // just one.
    signal openChosen(int bookId, string kind)
    // versions as in DownloadDialog's options
    signal downloadChosen(var book, var versions)
    signal deleteChosen(var book, string kind)
    // As BookMenu's
    signal openWithChosen(var target, var app)

    function show(newBook) {
        editions.reset()
        book = newBook
        actions.visible = false
        // The cover draws in the same pass as the rest of the page
        eink.requireHqUpdate()
        scrollToTop()
        kind = startingKind()
        chosenEdition = -1
        editions.loadEditions()
        loadDetails()
    }

    // The kind on the device if only one is, else the row's own, its ebook if it has both
    function startingKind() {
        const onDevice = Books.kindsOnDevice(book, downloads)
        if (onDevice.length === 1)
            return onDevice[0]
        const own = (book.variants || []).filter(v => v.bookId === book.id).map(v => v.kind)
        return own.indexOf("audiobook") >= 0 && own.indexOf("ebook") < 0 ? "audiobook" : "ebook"
    }

    function choose(newKind) {
        kind = newKind
        chosenEdition = -1
        loadDetails()
    }

    function chooseEdition(bookId) {
        chosenEdition = bookId
        loadDetails()
    }

    // The described edition's details, once its place among the editions is known, so an
    // edition that isn't the kind's first isn't asked for on the way
    function loadDetails() {
        if (editions.ready || editions.editionIds.length <= 1 || downloads.isOnDevice(editionId))
            editions.load(editionId)
    }

    BookEditions {
        id: editions
        book: page.book
        // Once editionId has caught up with the editions
        onReadyChanged: Qt.callLater(page.loadDetails)
    }

    // Whether the work has an ebook and an audiobook to switch between
    readonly property bool hasKinds: {
        const kinds = (book.variants || []).map(v => v.kind)
        return kinds.indexOf("ebook") >= 0 && kinds.indexOf("audiobook") >= 0
    }
    // The edition described: the one chosen, else the kind's starting one, else until the
    // editions are known one on the device, else the version's record
    readonly property int editionId: {
        if (chosenEdition >= 0)
            return chosenEdition
        if (downloads.revision < 0)
            return book.id ?? -1
        const starting = editions.startingEdition(kind)
        if (starting !== undefined)
            return starting.bookId
        const onDevice = (book.editionIds || []).find(id => downloads.kindsOnDevice(id).indexOf(kind) >= 0)
        if (onDevice !== undefined)
            return onDevice
        const variant = (book.variants || []).find(v => v.kind === kind)
        return variant ? variant.bookId : book.id ?? -1
    }
    onEditionIdChanged: loadDetails()
    // The edition as a list row, or null until its details arrive
    readonly property var entry: editions.entry(editionId)
    // The record described: the edition's, or the book's until the edition's arrives
    readonly property var record: entry || book
    // The chosen version, as in DownloadDialog's options, or null if it has no file or it
    // isn't known yet
    readonly property var version: {
        const known = editions.version(editionId, kind)
        if (known !== null || hasKinds || editionId !== book.id)
            return known
        // A row with no versions listed still has the file Downloads would pick (see
        // Books.versions)
        return Books.versions(book, downloads).find(v => v.fileId !== undefined) || null
    }
    // GET /books/:id for the edition, once loaded
    readonly property var details: editions.detailsById[editionId] || ({})
    // The edition alone, as a book of its own record only, for Open with and Delete
    readonly property var editionBook: Object.assign({}, record, {
        id: editionId, editionIds: [editionId],
        variants: (record.variants || []).filter(v => v.bookId === editionId && v.fileId !== undefined)
    })
    readonly property bool versionOnDevice: downloads.revision >= 0 && version !== null
                                            && Books.versionOnDevice(version, downloads)
    // What Open with opens (see Books.openWithTarget), for the chosen version
    readonly property var openWithTarget: version === null || downloads.revision < 0 ? null
                                          : Books.openWithTarget(editionBook, downloads, hasKinds ? kind : "")
    // One file per format, its primary first (see bookOrbit.formatFiles()). Only the chosen
    // version's when there's a choice.
    readonly property var files: entry === null ? []
                                 : bookOrbit.formatFiles(entry).filter(f => !hasKinds || f.kind === kind)
    // Files on the device, shown as the system shows them: "Internal
    // memory/Books/Dune.epub"
    readonly property var devicePaths: {
        if (downloads.revision < 0)
            return []
        let paths = downloads.pathsOnDevice(editionId)
        // Only the chosen version's, when there's a choice
        if (hasKinds)
            paths = paths.filter(path => downloads.kindOf(path.split(".").pop()) === kind)
        return paths.map(path => path.replace(/^.*\/mnt\/ext1\//, qsTr("Internal memory", "@DeviceMemory") + "/"))
    }

    title: qsTr("Book info", "@BookInfo") + " / " + (book.title || "")

    // Cover with the main fields beside it
    Item {
        width: parent.width
        height: Math.max(cover.height, kindSwitch.visible ? kindSwitch.y + kindSwitch.height : fields.height)

        // Loaded before the page first draws, so the screen updates once rather than
        // again when it arrives. It's a PNG from the cover cache.
        Cover {
            id: cover
            width: Units.dp(197)
            height: Units.dp(297)
            book: page.record
            placeholder: "book_card_dummy_cover_land"
            asynchronous: false
        }

        Column {
            id: fields
            x: cover.width + Units.dp(15)
            width: parent.width - x

            Item {
                visible: bookOrbit.session.online
                width: parent.width
                height: Units.dp(55)

                // The icon has a wide edge, so it starts left of and above the fields
                IconButton {
                    objectName: "favouriteButton"
                    readonly property var bookIds: Books.recordIds(page.book).concat([page.editionId])
                    readonly property bool favourite: bookOrbit.favourites.revision >= 0
                                                      && bookOrbit.favourites.hasAny(bookIds)
                    x: -Units.dp(9)
                    y: -Units.dp(6)
                    width: Units.dp(50)
                    height: Units.dp(50)
                    icon: favourite ? "sort_by_favorite_painted" : "sort_by_favorite"
                    onClicked: bookOrbit.favourites.toggle(bookIds, page.editionId)
                }
            }
            // Label and value, plus the field and names for links
            Repeater {
                model: [
                    [qsTr("Title", "@Title"), page.record.title || ""],
                    [(page.record.authors || []).length > 1 ? qsTr("Authors", "@Authors") : qsTr("Author", "@Author"),
                     (page.record.authors || []).join(", "),
                     "author", page.record.authors || []],
                    [qsTr("Series", "@Series"), page.record.seriesText || "",
                     "series", page.record.seriesName ? [page.record.seriesName] : []],
                ]
                InfoField {
                    required property var modelData
                    required property int index
                    objectName: ["titleField", "authorField", "seriesField"][index]
                    width: fields.width
                    label: modelData[0]
                    value: modelData[1]
                    tappable: modelData.length > 2 && modelData[3].length > 0
                    onClicked: page.booksOfChosen(modelData[2], modelData[3])
                }
            }
            InfoField {
                objectName: "editionField"
                width: fields.width
                label: qsTr("Edition")
                value: editions.label(page.editionId)
                tappable: true
                onClicked: page.booksOfChosen("editions", [String(page.book.id)])
            }
            InfoField {
                objectName: "fileField"
                width: fields.width
                label: page.devicePaths.length > 1 ? qsTr("Files", "@Files") : qsTr("File name", "@FileName")
                value: page.devicePaths.join("\n")
            }
        }

        // AUDIOBOOK | EBOOK, level with the bottom of the cover, or under the fields
        // if they reach further. The chosen half is black, like the footer's tabs.
        Rectangle {
            id: kindSwitch
            objectName: "kindSwitch"
            visible: page.hasKinds
            x: fields.x
            y: Math.max(fields.height + Units.dp(10), cover.height - height)
            width: fields.width
            height: Units.dp(30)
            radius: height / 2
            border.width: 1
            border.color: "black"

            Repeater {
                model: [[Books.kindName("audiobook"), "audiobook"], [Books.kindName("ebook"), "ebook"]]
                Item {
                    id: half
                    required property var modelData
                    required property int index
                    readonly property bool chosen: page.kind === modelData[1] || halfMouse.pressed
                    objectName: modelData[1] + "Half"
                    x: index * kindSwitch.width / 2
                    width: kindSwitch.width / 2
                    height: kindSwitch.height

                    // A rounded end on the outside, square towards the middle
                    Rectangle {
                        visible: half.chosen
                        anchors.fill: parent
                        radius: kindSwitch.radius
                        color: "black"
                    }
                    Rectangle {
                        visible: half.chosen
                        x: half.index === 0 ? parent.width - width : 0
                        width: kindSwitch.radius
                        height: parent.height
                        color: "black"
                    }
                    StyledText {
                        anchors.centerIn: parent
                        text: half.modelData[0]
                        color: half.chosen ? "white" : "black"
                        size: Units.body
                        font.capitalization: Font.AllUppercase
                    }
                    MouseArea {
                        id: halfMouse
                        anchors.fill: parent
                        onClicked: page.choose(half.modelData[1])
                    }
                }
            }
            // Between the halves
            Line {
                vertical: true
                x: parent.width / 2
            }
        }
    }

    Item { width: 1; height: Units.dp(17) }   // space below the cover

    // ADDED, SIZE, FORMAT
    InfoCells {
        objectName: "fileCells"
        width: parent.width
        cells: [
            [qsTr("Added", "@Added"), Format.dateTime(page.record.addedAt, twelveHourClock)],
            // Size per format, in the same order
            [qsTr("Size", "@Size"), page.files.map(f => Format.fileSize(f.sizeBytes)).join(", ")],
            [qsTr("Format", "@Format"), Format.formats(page.files.map(f => f.format))],
        ]
    }
    // From the book's details, once loaded
    InfoCells {
        objectName: "detailCells"
        width: parent.width
        showTopLine: false
        cells: [
            [qsTr("Published"), Format.date(page.details.publishedDate, page.details.publishedYear)],
            // Audiobooks have a length instead of pages
            (page.hasKinds ? page.kind === "ebook" : page.details.pageCount || !page.details.audioMetadata)
                ? [qsTr("Pages", "@Pages"), page.details.pageCount ? Format.number(page.details.pageCount) : ""]
                : [qsTr("Length", "@AboutTrackDuration"), Format.duration((page.details.audioMetadata || {}).durationSeconds)],
            [qsTr("Language", "@BookLanguage"), page.details.language || ""],
        ]
    }
    // A little more space under the cells than between fields, to separate the
    // sections
    Item { width: 1; height: Units.dp(16) }

    InfoField {
        objectName: "publisherField"
        width: parent.width
        label: qsTr("Publisher", "@Publisher")
        value: page.details.publisher || ""
    }
    InfoField {
        objectName: "genresField"
        width: parent.width
        label: qsTr("Genres", "@Genres")
        value: (page.details.genres || []).join(", ")
    }
    InfoField {
        objectName: "descriptionField"
        width: parent.width
        label: qsTr("Description", "@Description")
        value: page.details.description || ""
        showLine: false
    }

    // Over the page: CHOOSE ACTION and its menu
    overlay: [
        // CHOOSE ACTION, between the page buttons: rounded at the top, its bottom edge off
        // the screen
        Rectangle {
            objectName: "chooseAction"
            visible: page.version !== null
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height - page.pageButtons.height
            width: Units.dp(384)
            height: page.pageButtons.height + radius
            radius: Units.dp(6)
            border.width: 1
            border.color: "black"
            color: actionMouse.pressed ? "black" : "white"

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: (page.pageButtons.height - height) / 2
                spacing: Units.dp(8)
                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Choose action")
                    color: actionMouse.pressed ? "white" : "black"
                    size: Units.body
                    font.capitalization: Font.AllUppercase
                }
                ThemeIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "arrow_up"
                    inverted: actionMouse.pressed
                }
            }
            PressArea {
                id: actionMouse
                anchors.fill: parent
                onClicked: actions.visible = true
            }
        },

        // The menu, in the middle of the faded page. Tapping outside closes it.
        Item {
            id: actions
            objectName: "actions"
            anchors.fill: parent
            visible: false
            onVisibleChanged: {
                openWithItem.expanded = false
                // The cover fades or returns in the same pass as the rest
                eink.requireHqUpdate()
            }

            Fade {
                anchors.fill: parent
                onTapped: actions.visible = false
            }

            PopupMenu {
                minWidth: Units.dp(280)
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2

                // Only when there's no Open with, as for audiobooks: an ebook opens straight
                // from the list
                PopupMenuItem {
                    objectName: "openBook"
                    visible: page.versionOnDevice && page.openWithTarget === null
                    icon: "e3_menu_open"
                    text: qsTr("Open book", "@OpenBook")
                    onClicked: {
                        actions.visible = false
                        page.chosenEdition = page.editionId
                        page.openChosen(page.version.bookId, page.hasKinds ? page.kind : "")
                    }
                }
                PopupMenuItem {
                    objectName: "download"
                    visible: !page.versionOnDevice
                    icon: "download_from_cloud"
                    text: qsTr("Download", "@Download")
                    onClicked: {
                        actions.visible = false
                        page.chosenEdition = page.editionId
                        page.downloadChosen(page.version.book, [page.version])
                    }
                }
                OpenWithItem {
                    id: openWithItem
                    target: page.openWithTarget
                }
                Repeater {
                    model: openWithItem.apps
                    PopupMenuItem {
                        required property var modelData
                        objectName: modelData.name
                        subItem: true
                        text: modelData.name
                        // Closing empties this Repeater and destroys the item, so ids and
                        // modelData are read first
                        onClicked: {
                            const infoPage = page
                            const target = page.openWithTarget
                            const app = modelData
                            actions.visible = false
                            infoPage.openWithChosen(target, app)
                        }
                    }
                }
                PopupMenuItem {
                    objectName: "deleteBook"
                    visible: page.versionOnDevice
                    icon: "trash"
                    text: qsTr("Delete", "@Delete")
                    onClicked: {
                        actions.visible = false
                        page.chosenEdition = page.editionId
                        page.deleteChosen(page.editionBook, page.hasKinds ? page.kind : "")
                    }
                }
            }
        }
    ]
}
