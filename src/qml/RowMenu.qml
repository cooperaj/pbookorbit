import QtQuick
import "units.js" as Units

// The menu of a list's row, modelled on the system library's. Holding a row for two seconds
// frames it briefly (ListRow's focused), then everything but that row fades and the menu
// opens to its right with an arrow pointing at it, level with the row if it fits or moved up
// to stay on screen. Tapping outside closes it. The list can't scroll meanwhile, and the
// fade leaves a gap that follows the row, so the row itself stays unfaded.
//
// Fill with PopupMenuItems. BookMenu is a book's, CollectionMenu a collection's.
Item {
    id: rowMenu
    default property alias items: menu.items
    // The held row, until the menu opens; null if it went away meanwhile (the list
    // reloaded)
    property ListRow heldRow: null
    // The row and its list while the menu is open. The row goes null if the list drops it.
    property ListRow shownRow: null
    property ListView shownList: null
    // The row and its list in this item's coordinates
    property rect rowRect
    property rect listRect

    // About to show for shownRow
    signal opening()

    visible: false

    // Frames the row, then opens the menu beside it
    function open(row) {
        close()
        heldRow = row
        heldRow.focused = true
        focusTimer.restart()
    }

    function close() {
        focusTimer.stop()
        if (heldRow)
            heldRow.focused = false
        heldRow = null
        if (shownList)
            shownList.interactive = true
        shownRow = null
        shownList = null
        visible = false
    }

    // Long enough for the frame to show on e-ink before the menu replaces it
    Timer {
        id: focusTimer
        interval: 400
        onTriggered: rowMenu.show()
    }

    function show() {
        const row = heldRow
        if (!row)
            return
        row.focused = false
        heldRow = null
        const view = row.ListView.view
        if (!view)
            return
        // Also ends a drag the held finger may have started
        view.interactive = false
        shownRow = row
        shownList = view
        placeRow()
        opening()
        visible = true
    }

    // Where the row and its list are on screen now
    function placeRow() {
        if (!shownRow || !shownList)
            return
        const rowPos = shownRow.mapToItem(rowMenu, 0, 0)
        const listPos = shownList.mapToItem(rowMenu, 0, 0)
        rowRect = Qt.rect(rowPos.x, rowPos.y, shownRow.width, shownRow.height)
        listRect = Qt.rect(listPos.x, listPos.y, shownList.width, shownList.height)
    }
    Connections {
        target: rowMenu.shownRow
        function onYChanged() { rowMenu.placeRow() }
        function onHeightChanged() { rowMenu.placeRow() }
    }
    Connections {
        target: rowMenu.shownList
        function onContentYChanged() { rowMenu.placeRow() }
    }

    // The faded window, around the row where it shows in the list
    readonly property real gapTop: Math.max(rowRect.y, listRect.y)
    readonly property real gapBottom: Math.max(gapTop, Math.min(rowRect.y + rowRect.height,
                                                                listRect.y + listRect.height))
    Fade {
        width: parent.width
        height: rowMenu.gapTop
    }
    Fade {
        y: rowMenu.gapBottom
        width: parent.width
        height: parent.height - y
    }
    Fade {
        y: rowMenu.gapTop
        width: rowMenu.rowRect.x
        height: rowMenu.gapBottom - y
    }
    Fade {
        x: rowMenu.rowRect.x + rowMenu.rowRect.width
        y: rowMenu.gapTop
        width: parent.width - x
        height: rowMenu.gapBottom - y
    }
    // Tapping anywhere but the menu closes it, the row included. Over the fades, which
    // only fade.
    MouseArea {
        anchors.fill: parent
        onClicked: rowMenu.close()
    }

    PopupMenu {
        id: menu
        // Top level with the row
        minWidth: Units.dp(274)
        x: parent.width - Units.dp(22) - width
        y: Math.max(rowMenu.listRect.y,
                    Math.min(rowMenu.rowRect.y, parent.height - Units.dp(11) - height))
    }

    // The arrow: the theme's pointer laid over the menu's left border, level with the row's
    // middle but never past the rounded corners
    ThemeIcon {
        id: pointer
        name: "context_menu_pointer"
        x: menu.x + menu.border.width - width + 1
        y: Math.max(menu.y + menu.radius,
                    Math.min(rowMenu.rowRect.y + rowMenu.rowRect.height / 2 - height / 2,
                             menu.y + menu.height - menu.radius - height))
    }
}
