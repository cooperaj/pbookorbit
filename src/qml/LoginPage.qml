import QtQuick
import QtQuick.Controls
import "units.js" as Units
import "night.js" as Night

// Sign-in form, centred: server, username and password fields, status line and button. Uses
// the BookOrbit website's username and password. The server is a field until a sign-in
// succeeds, then a pill whose cross clears it. With no network, signing in can't work, so a
// message with a Connect button shows instead. When only the server didn't reply, the form
// stays, with that error.
Item {
    id: page
    // The form can slide up under the header while the keyboard is open
    clip: true

    // True while either field has focus, for faster e-ink updates
    readonly property bool typing: serverField.activeFocus || usernameField.activeFocus
                                   || passwordField.activeFocus
    readonly property string server: bookOrbit.session.serverUrl !== "" ? bookOrbit.session.serverUrl : serverField.text.trim()
    readonly property bool canSignIn: !bookOrbit.session.busy && server !== "" && usernameField.text !== ""
                                      && passwordField.text !== ""

    function signIn() {
        if (!canSignIn)
            return
        // The button doesn't take focus, so the field would keep it and the keyboard would
        // stay up. Clear focus and close the keyboard first.
        page.forceActiveFocus()
        Qt.inputMethod.hide()
        bookOrbit.session.signIn(page.server, usernameField.text, passwordField.text)
        passwordField.text = ""
    }

    // How far the form shifts up so the focused field clears the on-screen keyboard. Set in
    // one step, since animation on e-ink is just extra redraws.
    property real keyboardShift: 0

    function updateKeyboardShift() {
        const field = serverField.activeFocus ? serverField
                    : usernameField.activeFocus ? usernameField
                    : passwordField.activeFocus ? passwordField : null
        const keyboard = Qt.inputMethod.keyboardRectangle   // window coordinates
        if (!field || !Qt.inputMethod.visible || keyboard.height <= 0) {
            keyboardShift = 0
            return
        }
        // The field's bottom with the form unshifted, plus a gap
        const fieldBottom = field.mapToItem(null, 0, field.height).y + keyboardShift + Units.dp(16)
        keyboardShift = Math.max(0, fieldBottom - keyboard.y)
        diagnostics.trace("keyboard at y " + keyboard.y + ", form moved up " + keyboardShift)
    }

    // The keyboard's rectangle arrives shortly after it's reported visible
    Connections {
        target: Qt.inputMethod
        function onVisibleChanged() { Qt.callLater(page.updateKeyboardShift) }
        function onKeyboardRectangleChanged() { Qt.callLater(page.updateKeyboardShift) }
    }

    // Field label, under its underline, left aligned
    component FieldLabel: StyledText {
        width: parent.width
        topPadding: Units.dp(3)
        size: Units.body
        font.capitalization: Font.AllUppercase
    }

    // Faint grey fill with an underline that thickens while typing
    component FormField: TextField {
        id: field
        width: parent.width
        // As StyledText
        font.family: accessibility.fontFamily
        font.pointSize: Units.body * Units.textScale()
        font.bold: accessibility.boldText
        leftPadding: Units.dp(10)
        rightPadding: Units.dp(10)
        topPadding: Units.dp(10)
        bottomPadding: Units.dp(10)
        background: Rectangle {
            color: "#f5f5f5"
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                // Device pixels, like the native buttons' borders
                height: field.activeFocus ? 4 : 2
                color: "black"
            }
        }
    }

    readonly property bool noNetwork: !bookOrbit.session.online && !bookOrbit.session.networkConnected

    Column {
        id: form
        objectName: "signInForm"
        visible: !page.noNetwork
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -page.keyboardShift
        width: Math.min(parent.width - 2 * Units.dp(20), Units.dp(360))
        spacing: Units.dp(18)

        // Same height with the pill as with the field and label, so the form doesn't move
        // when the server is cleared. The label's space separates the pill from the form.
        Column {
            width: parent.width
            height: serverField.implicitHeight + serverLabel.implicitHeight
            FormField {
                id: serverField
                objectName: "serverField"
                visible: bookOrbit.session.serverUrl === ""
                text: bookOrbit.session.suggestedServer
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                onAccepted: usernameField.forceActiveFocus()
                onActiveFocusChanged: Qt.callLater(page.updateKeyboardShift)
            }
            // The saved server, in the accent colour, at field height
            Rectangle {
                id: serverPill
                objectName: "serverPill"
                visible: bookOrbit.session.serverUrl !== ""
                width: parent.width
                height: serverField.implicitHeight
                radius: height / 2
                color: Night.color(bookOrbit.theme.accentColor)
                readonly property color textColor: Night.color(bookOrbit.theme.accentTextColor)

                StyledText {
                    objectName: "serverPillText"
                    anchors.left: parent.left
                    anchors.leftMargin: Units.dp(16)
                    anchors.right: forget.left
                    anchors.verticalCenter: parent.verticalCenter
                    // https:// is assumed, so only http:// is shown
                    text: bookOrbit.session.serverUrl.replace(/^https:\/\//, "")
                    color: serverPill.textColor
                    size: Units.body
                    elide: Text.ElideMiddle
                }
                IconButton {
                    id: forget
                    objectName: "forgetServer"
                    anchors.right: parent.right
                    anchors.rightMargin: Units.dp(4)
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.height
                    height: parent.height
                    // The theme's cross is black; inverted to white on darker accents
                    icon: "close"
                    inverted: serverPill.textColor.hslLightness > 0.5
                    iconSize: Units.dp(20)
                    fallbackText: "×"
                    enabled: !bookOrbit.session.busy
                    onClicked: {
                        serverField.text = bookOrbit.session.suggestedServer
                        bookOrbit.session.forgetServer()
                    }
                }
            }
            FieldLabel {
                id: serverLabel
                visible: serverField.visible
                text: qsTr("Server")
            }
        }

        Column {
            width: parent.width
            FormField {
                id: usernameField
                objectName: "usernameField"
                text: bookOrbit.session.username
                inputMethodHints: Qt.ImhNoAutoUppercase
                onAccepted: passwordField.forceActiveFocus()
                onActiveFocusChanged: Qt.callLater(page.updateKeyboardShift)
            }
            FieldLabel { text: qsTr("Username") }
        }

        Column {
            width: parent.width
            FormField {
                id: passwordField
                objectName: "passwordField"
                echoMode: TextInput.Password
                onAccepted: page.signIn()
                onActiveFocusChanged: Qt.callLater(page.updateKeyboardShift)
            }
            FieldLabel { text: qsTr("Password") }
        }

        // The last error. Keeps its space so the button doesn't jump.
        StyledText {
            objectName: "errorText"
            width: parent.width
            height: Math.max(implicitHeight, Units.dp(40))
            text: bookOrbit.session.busy ? "" : bookOrbit.session.error
            size: Units.body
            wrapMode: Text.Wrap
        }

        PillButton {
            objectName: "signInButton"
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Sign in")
            busy: bookOrbit.session.busy
            enabled: page.canSignIn
            onClicked: page.signIn()
        }
    }

    EmptyState {
        objectName: "offlineState"
        anchors.fill: parent
        visible: page.noNetwork
        title: qsTr("Currently offline")
        text: qsTr("Connect to Wi-Fi to sign in to BookOrbit.")

        // Shows the system's Wi-Fi dialog, and the form again once connected
        Item {
            width: parent.width
            height: connectButton.height + Units.dp(30)
            PillButton {
                id: connectButton
                objectName: "connectButton"
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Connect")
                busy: bookOrbit.session.busy
                onClicked: bookOrbit.session.goOnline()
            }
        }
    }
}
