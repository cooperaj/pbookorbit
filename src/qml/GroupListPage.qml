import QtQuick

// A list of collections, series or authors (the Collections, Series and Authors tabs, and
// an author's series): one GroupRow per group, all loaded at once, in the ListPage frame.
// The spinner shows until the groups are loaded, unless offline, where they come from the
// downloads; then the empty state if there are none. Filtered by format, groups show once
// every group's books have been looked up; downloaded only uses the downloaded books.
ListPage {
    id: page

    model: groups ? groups.model : null
    jumpSections: groups ? groups.jumpSections : []
    error: groups ? groups.error : ""

    // The list shown: bookOrbit.collections, series, authors or authorSeries. None, for a
    // page whose rows are set some other way.
    property var groups: null
    property bool loaded: groups ? groups.loaded && (groups.allLookedUp || !filteredByFormat) : false
    // Filtered to the downloaded books, or else to a content type, which needs every group's
    // books looked up
    readonly property bool filteredToDownloads: !!query && query.hasContentType && query.downloadedOnly
    readonly property bool filteredByFormat: !!query && query.hasContentType && !query.allContent
                                             && !filteredToDownloads
    // What a group is, "author" or "series", for the empty state
    property string kind
    readonly property bool authors: kind === "author"
    // The empty state's text when nothing is filtered out
    property string unfilteredText

    emptyTitle: !filteredByFormat ? (authors ? qsTr("No authors") : qsTr("No series"))
                : query.ebooks ? (authors ? qsTr("No authors with ebooks") : qsTr("No series with ebooks"))
                : (authors ? qsTr("No authors with audiobooks") : qsTr("No series with audiobooks"))
    emptyText: !online ? (authors ? qsTr("You're currently offline, only authors of downloaded books can be shown.")
                                  : qsTr("You're currently offline, only series with downloaded books can be shown."))
               : filteredToDownloads ? (authors ? qsTr("Turn off Downloaded only to see every author.")
                                                : qsTr("Turn off Downloaded only to see every series."))
               : filteredByFormat ? (authors ? qsTr("Tick Ebooks and Audiobooks to see every author.")
                                             : qsTr("Tick Ebooks and Audiobooks to see every series."))
               : unfilteredText
    // The client's, unless set
    property bool online: bookOrbit.session.online

    // Whether the user's own groups have a menu, opened by holding a row (collections)
    property bool hasMenu: false

    signal groupClicked(var group)
    signal groupHeld(GroupRow row)

    loading: !loaded && online
    empty: loaded
    // The rows in view have their books looked up, not while hidden
    onRowsWanted: (first, last) => { if (visible && groups) groups.lookUpRows(first, last) }

    delegate: GroupRow {
        id: groupRow
        required property var book
        group: book
        holdable: page.hasMenu && book.isOwner === true
        onClicked: page.groupClicked(book)
        onHeld: page.groupHeld(groupRow)
    }
}
