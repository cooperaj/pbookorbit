import QtQuick
import QtQuick.Controls
import "units.js" as Units

// A dialog with a text field, like the system library's for collections, measured on an Era
// Color: a title with a cross, a boxed field, and what the dialog adds below it (NameDialog,
// AddToCollectionDialog). It sits where the keyboard won't cover it.
//
// show() opens it. Enter, or accept(), sends accepted() with the text, unless it's empty,
// and the dialog stays, waiting, until close() or fail().
Item {
    id: dialog
    property string heading
    property string placeholder
    property int maximumLength: 255
    // Why the last text wasn't taken, under the field
    property string error
    property bool waiting: false
    // For faster e-ink updates
    readonly property alias typing: field.activeFocus
    // Its bottom edge, down the window
    property real bottomRatio: 0.498
    // Below the field, across the inside of the box
    default property alias content: contentArea.data
    property real contentHeight: 0
    // The most contentHeight can be without the dialog reaching the top
    readonly property real contentSpace: panel.bottomEdge - Units.dp(10) - panel.contentTop - panel.border.width
    // The field's sides within the content
    readonly property real fieldInset: field.x - panel.border.width
    readonly property real cornerRadius: panel.radius - panel.border.width

    signal accepted(string text)

    visible: false

    // With the keyboard open if typing is what it's for
    function show(text, startTyping) {
        field.text = text
        error = ""
        waiting = false
        visible = true
        if (startTyping) {
            field.forceActiveFocus()
            field.cursorPosition = field.text.length
        }
    }

    function clearText() {
        field.text = ""
    }

    function close() {
        if (!visible)
            return
        hideKeyboard()
        waiting = false
        visible = false
    }

    function fail(message) {
        waiting = false
        error = message
    }

    function accept() {
        const text = field.text.trim()
        if (waiting || text === "")
            return
        error = ""
        waiting = true
        accepted(text)
    }

    function hideKeyboard() {
        dialog.forceActiveFocus()
        Qt.inputMethod.hide()
    }

    // Closing the keyboard ends editing. Tapping the field opens it again.
    Connections {
        target: Qt.inputMethod
        enabled: dialog.visible
        function onVisibleChanged() {
            if (!Qt.inputMethod.visible && field.activeFocus)
                dialog.forceActiveFocus()
        }
    }

    // Taps on the faded window do nothing
    Fade {
        anchors.fill: parent
    }

    Panel {
        id: panel
        objectName: "formPanel"
        // Fixed at the bottom, clear of the system's keyboard so it doesn't move as that
        // opens, or higher for a taller keyboard. It grows upwards.
        readonly property real keyboardTop: Qt.inputMethod.visible && Qt.inputMethod.keyboardRectangle.height > 0
                                            ? Qt.inputMethod.keyboardRectangle.y : dialog.height
        readonly property real bottomEdge: Math.min(Math.round(dialog.height * dialog.bottomRatio), keyboardTop - Units.dp(4))
        x: Units.dp(54)
        y: bottomEdge - height
        width: parent.width - 2 * x
        height: contentTop + dialog.contentHeight + border.width
        readonly property real contentTop: errorText.visible ? errorText.y + errorText.height : field.y + field.height

        StyledText {
            objectName: "heading"
            anchors.left: parent.left
            anchors.leftMargin: Units.dp(27)
            anchors.right: cross.left
            anchors.verticalCenter: cross.verticalCenter
            text: dialog.heading
            size: Units.body
            font.bold: true
            elide: Text.ElideRight
        }
        IconButton {
            id: cross
            objectName: "closeButton"
            anchors.right: parent.right
            anchors.rightMargin: Units.dp(12)
            y: Units.dp(34) - height / 2
            width: Units.dp(48)
            height: Units.dp(38)
            icon: "close"
            pressedIcon: "close_inv"
            fallbackText: "×"
            enabled: !dialog.waiting
            onClicked: dialog.close()
        }
        Line {
            id: titleLine
            y: Units.dp(54)
            inset: Units.dp(15)
        }

        TextField {
            id: field
            objectName: "formField"
            x: Units.dp(19)
            y: Units.dp(69)
            width: parent.width - 2 * x
            height: Math.max(Units.dp(56), implicitHeight)
            leftPadding: Units.dp(15)
            rightPadding: Units.dp(15)
            verticalAlignment: TextInput.AlignVCenter
            // As StyledText
            font.family: accessibility.fontFamily
            font.pointSize: Units.body * Units.textScale()
            font.bold: accessibility.boldText
            placeholderText: dialog.placeholder
            placeholderTextColor: Units.grey("#717171")
            maximumLength: dialog.maximumLength
            readOnly: dialog.waiting
            // Device pixels, like the native field's
            background: Rectangle {
                color: "white"
                border.width: field.activeFocus ? 3 : 1
                border.color: "black"
            }
            onAccepted: dialog.accept()
        }
        StyledText {
            id: errorText
            objectName: "formError"
            visible: text !== ""
            x: field.x
            y: field.y + field.height + Units.dp(8)
            width: field.width
            text: dialog.error
            size: Units.bodySmall
            wrapMode: Text.Wrap
        }

        Item {
            id: contentArea
            x: panel.border.width
            y: panel.contentTop
            width: panel.width - 2 * x
            height: dialog.contentHeight
        }
    }
}
