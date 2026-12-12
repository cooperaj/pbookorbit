import QtQuick
import "format.js" as Format

// One collection or series in the Collections or Series list, laid out like BookRow (see
// ListRow): a stack of two covers (the second smaller and behind), then the name, then the
// authors by surname (elided) with their formats at the right, then the book count. Tapping
// sends clicked().
//
// An author row (Authors list) shows their photo, or initials if there's none
// (AuthorPortrait), their name, their books' formats, and book and series counts, e.g. "6
// books | 2 series".
ListRow {
    id: row
    // A row from bookOrbit.collections, series or authors
    property var group

    readonly property bool isAuthor: group.kind === "author"
    readonly property var stackBooks: group.covers || []
    readonly property int books: group.bookCount || 0
    // An author's series, once their books have loaded
    readonly property int series: isAuthor && group.seriesCount !== undefined ? group.seriesCount : 0

    title: group.name || ""
    subtitle: (group.authors || []).join(", ")
    details: [Format.count(books, "book"), series > 0 ? series + " series" : ""]
    formats: group.formats || []
    sectionStart: group.sectionStart === true
    sectionLabel: group.sectionLabel || ""

    picture: Item {
        anchors.fill: parent

        CoverStack {
            anchors.fill: parent
            stackCovers: row.stackBooks
            coverWidth: row.coverWidth
            coverHeight: row.coverHeight
            outline: !row.isAuthor
        }

        // Author photo or initials, 3:4, as wide as a cover, centred
        AuthorPortrait {
            objectName: "portrait"
            visible: row.isAuthor
            anchors.centerIn: parent
            width: row.coverWidth
            height: Math.round(row.coverWidth * 4 / 3)
            author: row.isAuthor ? row.group : ({})
        }
    }
}
