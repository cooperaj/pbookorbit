import QtQuick
import "units.js" as Units

InfoPage {
    id: page
    required property var backend
    readonly property bool syncing: backend.syncEnabled
    readonly property string stateCode: syncing ? backend.syncStatus : "off"
    readonly property bool busy: stateCode === "checking" || stateCode === "sending"
    readonly property bool choice: ["local", "pending", "server", "unbased", "conflict"].includes(stateCode)
    property bool confirming: false
    property string epubState: ""
    property string epubError: ""
    property bool restartNeeded: false

    function readStartup() {
        epubState = backend.epubStartupStatus()
        epubError = ""
    }

    function changeStartup() {
        const enable = epubState === "off"
        const result = backend.setEpubStartup(enable)
        readStartup()
        if (result === (enable ? "on" : "off") && epubState === result)
            restartNeeded = true
        else
            epubError = result === "on" || result === "off" ? "error" : result
    }

    function startupMessage() {
        switch (epubError || epubState) {
        case "on-missing":
        case "missing": return qsTr("The EPUB starter is unavailable. Check free space and reopen PBookOrbit.")
        case "on-handler-conflict":
        case "handler-conflict": return qsTr("The EPUB starter differs from the bundled version. Check system/bin/pbo-epub.app. Your file was kept.")
        case "conflict": return qsTr("Check extensions.cfg and its backup. The EPUB setting could not be changed safely.")
        case "error": return qsTr("Could not read or save the EPUB setting. Check device storage.")
        default:
            if (restartNeeded)
                return qsTr("Restart the device to apply the change. Individual book settings stay in place.")
            return qsTr("Use the native reader and start PBookOrbit in the background. This device setting applies to all accounts. Individual book settings take priority.")
        }
    }

    Component.onCompleted: {
        if (visible)
            readStartup()
    }
    readonly property var entries: visible && syncing ? backend.syncBooks : []
    readonly property int batch: 12
    property int offset: 0
    onEntriesChanged: {
        if (offset >= entries.length)
            offset = 0
    }
    readonly property string selection: JSON.stringify([stateCode, backend.syncTitle,
                                                        backend.syncLocal, backend.syncRemote, backend.syncCanUpload])
    onSelectionChanged: confirming = false
    onVisibleChanged: {
        confirming = false
        if (visible && backend) {
            readStartup()
            scrollToTop()
        }
    }

    title: qsTr("Reading progress")

    function statusMessage() {
        switch (stateCode) {
        case "off": return qsTr("Sync is off. For supported EPUBs, PBookOrbit sends your position only if you are further ahead or BookOrbit has no position yet. With EPUB startup enabled, opening a book also applies changes from BookOrbit.")
        case "idle": return qsTr("Sync also detects books opened in the PocketBook library. Select an EPUB below to check it.")
        case "local": return qsTr("The device position is ready to send.")
        case "checking": return qsTr("Checking reading progress…")
        case "same": return qsTr("Both positions match.")
        case "offline": return qsTr("Offline. Your position will be checked when the connection returns.")
        case "sending": return qsTr("Sending your position to BookOrbit…")
        case "sent": return qsTr("Position sent to BookOrbit.")
        case "server": return qsTr("The position on BookOrbit has changed.")
        case "conflict": return qsTr("Both positions have changed. Choose which one to keep.")
        case "unbased": return qsTr("The positions differ. No shared position has been confirmed yet.")
        case "pending": return qsTr("Position awaiting confirmation. Close the book and check again.")
        case "unsupported": return qsTr("Sync is unavailable for this file or reader. Use a matching EPUB downloaded by this version and the native PocketBook reader.")
        case "error": return qsTr("Sync failed. Please try again.")
        default: return qsTr("The reading positions cannot be compared yet.")
        }
    }

    function sessionMessage(code) {
        switch (code) {
        case "conflict": return qsTr("Reading time saved on this device. Resolve the position conflict to send it.")
        case "position": return qsTr("Reading time saved. Waiting for the reader to save the position.")
        case "queued": return qsTr("Reading time queued")
        case "sending": return qsTr("Sending reading time…")
        case "sent": return qsTr("Reading time sent")
        case "offline": return qsTr("Offline")
        case "error": return qsTr("Could not send reading time")
        case "no-progress": return qsTr("Session skipped. No confirmed progress.")
        case "short": return qsTr("Session shorter than 10 seconds")
        case "unsupported": return qsTr("Reading time unavailable for this book")
        default: return qsTr("Waiting for a reading session")
        }
    }

    function bookStatus(code) {
        switch (code) {
        case "unmatched": return qsTr("Use Find books on this device in the library menu to match this EPUB.")
        case "unlinked": return qsTr("No matching BookOrbit file yet. Tap to download a copy for comparison.")
        case "local": return qsTr("Device position available")
        case "checking": return qsTr("Checking reading progress…")
        case "sending": return qsTr("Sending your position to BookOrbit…")
        case "ready": return qsTr("Ready to compare")
        case "same": return qsTr("Positions match")
        case "pending": return qsTr("Awaiting confirmation")
        case "sent": return qsTr("Sent to BookOrbit")
        case "offline": return qsTr("Offline")
        case "unsupported": return qsTr("Sync unavailable")
        case "error": return qsTr("Sync failed")
        case "conflict": return qsTr("Both positions changed")
        case "server": return qsTr("BookOrbit position changed")
        case "unbased": return qsTr("No common position yet")
        default: return qsTr("Position unknown")
        }
    }

    component Paragraph: StyledText {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    component Position: Column {
        required property string sourceName
        required property string location
        required property real percent

        width: parent.width
        spacing: Units.dp(4)
        Paragraph {
            font.bold: true
            text: parent.percent >= 0 ? qsTr("%1 · %2%").arg(parent.sourceName).arg(
                                           Math.round(parent.percent * 10) / 10) : parent.sourceName
        }
        Paragraph {
            size: Units.bodySmall
            text: parent.location || qsTr("Position unknown")
        }
    }

    Column {
        width: parent.width
        spacing: Units.dp(16)

        SwitchMenuItem {
            objectName: "syncSwitch"
            text: qsTr("Sync this account")
            checked: page.syncing
            enabled: page.stateCode !== "sending"
            onClicked: page.backend.syncEnabled = !page.syncing
        }
        SwitchMenuItem {
            objectName: "epubStartup"
            text: qsTr("Start with EPUBs")
            checked: page.epubState === "on" || page.epubState === "on-missing" || page.epubState === "on-handler-conflict"
            enabled: page.epubState === "off" || checked
            onClicked: page.changeStartup()
        }
        Paragraph {
            objectName: "epubStartupInfo"
            size: Units.bodySmall
            text: page.startupMessage()
        }
        Paragraph {
            visible: page.syncing && page.epubState === "on"
            size: Units.bodySmall
            text: qsTr("When you open an EPUB, changes from BookOrbit are applied automatically. If both positions changed, you choose. Offline, the book opens locally.")
        }
        Column {
            visible: page.syncing
            width: parent.width
            spacing: Units.dp(6)

            SwitchMenuItem {
                id: sessions
                objectName: "syncSessions"
                text: qsTr("Sync reading time")
                checked: page.backend.syncSessions
                onClicked: page.backend.syncSessions = !checked
            }
            Paragraph {
                size: Units.bodySmall
                text: qsTr("Reading time stays on the device until the reader saves your position. Only sessions with measurable forward progress are sent. BookOrbit lists the source as web. Turning off either sync switch discards pending sessions.")
            }
            Paragraph {
                objectName: "sessionStatus"
                visible: sessions.checked
                size: Units.bodySmall
                text: {
                    const parts = [page.sessionMessage(page.backend.syncSessionStatus)]
                    if (page.backend.syncSessionSeconds > 0)
                        parts.push(qsTr("Last session %1 s").arg(page.backend.syncSessionSeconds))
                    parts.push(qsTr("Pending %1").arg(page.backend.syncSessionCount))
                    return parts.join(" · ")
                }
            }
            PillButton {
                objectName: "retrySessions"
                width: parent.width
                visible: sessions.checked && page.backend.syncSessionCount > 0
                enabled: !["sending", "conflict"].includes(page.backend.syncSessionStatus)
                text: qsTr("Retry reading time")
                onClicked: page.backend.syncRetrySessions()
            }
        }
        Paragraph {
            visible: page.syncing && text !== ""
            size: Units.bodyLarge
            font.bold: true
            text: page.backend.syncTitle
        }
        Paragraph {
            objectName: "syncMessage"
            text: page.statusMessage()
        }
        Paragraph {
            objectName: "syncReason"
            visible: page.syncing && text !== ""
            text: page.backend.syncReason
        }
        Position {
            visible: page.syncing && (page.backend.syncLocal !== "" || page.choice)
            sourceName: qsTr("PocketBook")
            location: page.backend.syncLocal
            percent: page.backend.syncLocalPercent
        }
        Position {
            visible: page.syncing && (page.backend.syncRemote !== "" || page.choice)
            sourceName: qsTr("BookOrbit")
            location: page.backend.syncRemote
            percent: page.backend.syncRemotePercent
        }
        Paragraph {
            visible: page.choice && page.stateCode !== "local" && !page.backend.syncCanOpenServer
            text: qsTr("To use the BookOrbit position, close the book and check again. Some positions cannot be opened.")
        }
        PillButton {
            objectName: "syncNow"
            width: parent.width
            visible: page.syncing
            enabled: !page.busy
            text: qsTr("Check now")
            onClicked: page.backend.syncNow()
        }
        PillButton {
            objectName: "useServerPosition"
            width: parent.width
            visible: page.choice && page.backend.syncCanOpenServer && page.backend.syncRemote !== ""
            text: qsTr("Open at BookOrbit position")
            onClicked: page.backend.syncUseServer()
        }
        PillButton {
            objectName: "useLocalPosition"
            width: parent.width
            visible: page.choice && page.backend.syncCanUpload
            text: qsTr("Send device position")
            onClicked: page.confirming = true
        }
        SwitchMenuItem {
            objectName: "syncLogging"
            text: qsTr("Sync log")
            checked: page.backend.syncLogging
            onClicked: page.backend.syncLogging = !checked
        }
        Paragraph {
            size: Units.bodySmall
            text: qsTr("When enabled, sync diagnostics are saved in pbookorbit-sync.log at the root of the device storage.")
        }
        Column {
            visible: page.syncing
            width: parent.width
            spacing: Units.dp(8)

            Paragraph {
                size: Units.bodyLarge
                font.bold: true
                text: qsTr("EPUBs on this device")
            }
            Paragraph {
                text: books.count ? qsTr("Select a book to compare positions without sending progress.")
                                  : qsTr("No EPUBs on this device.")
            }
            Row {
                id: navigation
                visible: page.entries.length > page.batch
                width: parent.width
                PillButton {
                    width: parent.width / 3
                    text: "‹"
                    enabled: page.offset > 0
                    onClicked: page.offset -= page.batch
                }
                Paragraph {
                    width: parent.width / 3
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: (1 + page.offset / page.batch) + " / " + Math.ceil(page.entries.length / page.batch)
                }
                PillButton {
                    objectName: "syncNext"
                    width: parent.width / 3
                    text: "›"
                    enabled: page.offset + page.batch < page.entries.length
                    onClicked: page.offset += page.batch
                }
            }
            Repeater {
                id: books
                model: page.entries.slice(page.offset, page.offset + page.batch)
                delegate: PressableRow {
                    id: row
                    required property var modelData
                    required property int index
                    objectName: "syncBook" + index
                    enabled: !page.busy && modelData.bookId > 0
                    height: Math.max(Units.listElementHeight, details.height + Units.dp(18))
                    onClicked: {
                        page.scrollToTop()
                        page.backend.syncSelect(modelData.path)
                    }

                    Column {
                        id: details
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        spacing: Units.dp(4)
                        Paragraph {
                            font.bold: row.modelData.selected
                            color: row.foreground
                            text: row.modelData.title || row.modelData.path
                        }
                        Paragraph {
                            size: Units.bodySmall
                            color: row.foreground
                            text: row.modelData.selected ? qsTr("Selected · %1").arg(page.bookStatus(row.modelData.status))
                                                         : page.bookStatus(row.modelData.status)
                        }
                    }
                }
            }
        }
    }

    overlay: SystemDialog {
        id: confirmation
        objectName: "confirmUpload"
        anchors.fill: parent
        visible: page.confirming
        heading: qsTr("Send device position?")
        message: qsTr("This replaces the reading position on BookOrbit with the one on this device.")
        buttons: [[qsTr("Cancel", "@Cancel"), "cancel"], [qsTr("Send"), "send"]]
        onPressed: (action) => {
            if (!visible)
                return
            page.confirming = false
            if (action === "send")
                page.backend.syncUseLocal()
        }
    }
}
