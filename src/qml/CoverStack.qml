import QtQuick

// Two covers stacked, as a group's picture in a ListRow (GroupRow, or BookRow for a
// series in the library): the second smaller and behind in the top right corner, the
// first in front in the bottom left, or an outline while there are none.
Item {
    id: stack
    // [{id, coverVersion}], the first two shown
    property var stackCovers: []
    property int coverWidth
    property int coverHeight
    // No outline in place of covers, as for an author, whose portrait shows instead
    property bool outline: true

    // Behind, smaller, in the top right corner
    Cover {
        objectName: "backCover"
        visible: stack.stackCovers.length > 1
        x: stack.coverWidth - width
        width: Math.round(stack.coverWidth * 0.74)
        height: Math.round(stack.coverHeight * 0.74)
        corner: "topRight"
        book: stack.stackCovers.length > 1 ? stack.stackCovers[1] : ({})
    }
    // In front, in the bottom left corner, with a white edge over the one behind. Opaque,
    // to hide it.
    Cover {
        objectName: "frontCover"
        visible: stack.stackCovers.length > 0
        y: stack.coverHeight - height
        width: Math.round(stack.coverWidth * 0.86)
        height: Math.round(stack.coverHeight * 0.86)
        corner: "bottomLeft"
        edge: 2
        book: stack.stackCovers.length > 0 ? stack.stackCovers[0] : ({})
    }
    // No covers (yet): an outline in their place
    Rectangle {
        objectName: "noCovers"
        anchors.fill: parent
        visible: stack.stackCovers.length === 0 && stack.outline
        border.width: 1
        border.color: "#cccccc"
    }
}
