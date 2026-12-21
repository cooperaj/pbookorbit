import QtQuick
import "units.js" as Units

// Asks for a name, with Cancel and OK under the field (see FormDialog). The keyboard opens
// with it.
FormDialog {
    id: dialog

    function ask(name) {
        show(name, true)
    }

    contentHeight: Units.dp(19) + buttonRow.height

    DialogButtons {
        id: buttonRow
        y: Units.dp(19)
        width: parent.width
        cornerRadius: dialog.cornerRadius
        lineColor: "black"
        buttons: [[qsTr("Cancel", "@Cancel"), "cancel"], [qsTr("OK", "@OK"), "ok"]]
        enabled: !dialog.waiting
        onPressed: (action) => {
            if (action === "ok")
                dialog.accept()
            else
                dialog.close()
        }
    }
}
