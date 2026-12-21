import QtQuick
import "units.js" as Units

// The buttons along the bottom of a dialog (SystemDialog, NameDialog), with lines above and
// between them, inverted while pressed and greyed while not enabled. No height without any.
Item {
    id: row
    // Left to right, as [label, action]
    property var buttons: []
    property color lineColor: "#7f7f7f"
    // Of the dialog's inner corners, which the pressed look fills
    property real cornerRadius: 0

    signal pressed(var action)

    height: buttons.length > 0 ? Units.dp(54) : 0

    Repeater {
        model: row.buttons
        Item {
            id: button
            required property var modelData
            required property int index
            objectName: modelData[1] + "Button"
            x: index * width
            width: row.width / row.buttons.length
            height: row.height

            Rectangle {
                anchors.fill: parent
                anchors.topMargin: 1
                color: "black"
                visible: press.pressed
                // Square on top, rounded into the dialog's corners at the bottom
                bottomLeftRadius: button.index === 0 ? row.cornerRadius : 0
                bottomRightRadius: button.index === row.buttons.length - 1 ? row.cornerRadius : 0
            }
            StyledText {
                anchors.centerIn: parent
                text: button.modelData[0]
                color: press.pressed ? "white" : row.enabled ? "black" : Units.disabledColor
                size: Units.body
                font.capitalization: Font.AllUppercase
            }
            // Divider before this button
            Line {
                visible: button.index > 0
                vertical: true
                color: row.lineColor
            }
            PressArea {
                id: press
                anchors.fill: parent
                onClicked: row.pressed(button.modelData[1])
            }
        }
    }
    // Line above the buttons
    Line {
        visible: row.buttons.length > 0
        color: row.lineColor
    }
}
