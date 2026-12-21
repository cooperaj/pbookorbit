import QtQuick
import QtTest
import "../helpers"
import "../../../src/qml"

UiTestCase {
    id: test
    name: "ReaderSyncPage"

    Component {
        id: screen
        ReaderSyncPage {
            width: 600
            height: 800
            backend: QtObject {
                property bool syncEnabled: true
                property string startup: "off"
                property string startupFailure: ""
                function epubStartupStatus() { return startup }
                function setEpubStartup(enable) {
                    if (startupFailure)
                        return startupFailure
                    startup = enable ? "on" : "off"
                    return startup
                }
                property bool syncLogging: false
                property bool syncSessions: false
                property string syncSessionStatus: "idle"
                property int syncSessionCount: 0
                property int syncSessionSeconds: 0
                property int retries: 0
                function syncRetrySessions() { retries++ }
                property string syncReason: ""
                property var syncBooks: []
                property string selectedPath: ""
                function syncSelect(path) { selectedPath = path }
                property string syncStatus: "conflict"
                property string syncTitle: "Die Verwandlung"
                property string syncLocal: "epubcfi(/6/4!/4/22/1:283)"
                property string syncRemote: "epubcfi(/6/4!/4/22/1:0)"
                property real syncLocalPercent: 12.5
                property real syncRemotePercent: -1
                property bool syncCanUpload: true
                property bool syncCanOpenServer: false
                property int checks: 0
                property int uploads: 0
                property int opens: 0

                function syncNow() { checks++ }
                function syncUseLocal() { uploads++ }
                function syncUseServer() { opens++ }
            }
        }
    }

    function init() {
        root = createTemporaryObject(screen, test)
        verify(root)
        waitForRendering(root)
    }

    function cleanup() {
        textSettings(100)
    }

    function test_choiceNeedsAnExplicitAction() {
        expectText("Die Verwandlung")
        expectText("PocketBook · 12.5%")
        expectText("BookOrbit")
        expectText(root.backend.syncRemote)
        expectText(root.backend.syncLocal)
        verify(!find("useServerPosition").visible)
        tap("syncNow")
        compare(root.backend.checks, 1)
        root.backend.syncCanOpenServer = true
        compare(root.backend.opens, 0)
        tap("useServerPosition")
        compare(root.backend.opens, 1)
        compare(root.backend.uploads, 0)
    }

    function test_uploadNeedsConfirmationForTheCurrentPosition() {
        const dialog = find("confirmUpload")
        tap("useLocalPosition")
        verify(dialog.visible)
        tap("cancelButton", dialog)
        compare(root.backend.uploads, 0)

        tap("useLocalPosition")
        root.backend.syncRemote = "epubcfi(/6/4!/4/28/1:0)"
        verify(!dialog.visible)
        compare(root.backend.uploads, 0)

        tap("useLocalPosition")
        tap("sendButton", dialog)
        compare(root.backend.uploads, 1)
        compare(root.backend.opens, 0)
    }

    function test_noUploadWhenDeviceIsNotAhead() {
        tap("useLocalPosition")
        verify(find("confirmUpload").visible)
        root.backend.syncCanUpload = false
        verify(!find("confirmUpload").visible)
        verify(!find("useLocalPosition").visible)
        compare(root.backend.uploads, 0)
    }

    function test_unavailableStatesNeverOfferAnUploadOrJump() {
        root.backend.syncCanOpenServer = true
        for (const state of ["idle", "checking", "same", "offline", "sending", "sent",
                             "unknown", "unsupported", "error"]) {
            root.backend.syncStatus = state
            verify(!find("useLocalPosition").visible, state)
            verify(!find("useServerPosition").visible, state)
            verify(find("syncMessage").text.length > 0, state)
        }
        root.backend.syncEnabled = false
        expectNoText(root.backend.syncTitle)
        expectNoText(root.backend.syncLocal)
        expectNoText(root.backend.syncRemote)
    }

    function test_listShowsLocalBooksAndChoosingOneOnlyCompares() {
        root.backend.syncStatus = "idle"
        root.backend.syncTitle = ""
        root.backend.syncLocal = ""
        root.backend.syncRemote = ""
        expectText("No EPUBs on this device.")
        expectNoText("Select an EPUB to compare positions.")
        root.backend.syncBooks = [
            {title: "Kafka", path: "/Books/K.epub", status: "same", selected: true, bookId: 1},
            {title: "Other", path: "/Books/O.epub", status: "unlinked", selected: false, bookId: 2}
        ]
        expectNoText("No EPUBs on this device.")
        expectText("Select an EPUB to compare positions.")
        expectText("Selected · Positions match")
        expectText(/^No matching BookOrbit file/)
        tapText("Other")
        compare(root.backend.selectedPath, "/Books/O.epub")
        compare(root.backend.uploads, 0)
        compare(root.backend.opens, 0)
        root.backend.syncReason = "File has changed."
        expectText(root.backend.syncReason)
        root.backend.syncEnabled = false
        expectNoText("Other")
        expectNoText(root.backend.syncReason)
    }

    function test_libraryBatchesAndMissingMatch() {
        const items = []
        for (let i = 0; i < 13; ++i)
            items.push({title: "Local " + i, path: "/Books/" + i + ".epub",
                        status: "unmatched", selected: false, bookId: -1})
        root.backend.syncBooks = items
        const content = root.pageButtons.list
        const navigation = find("syncNext")
        tryVerify(() => content.contentHeight > content.height && navigation.visible && navigation.parent.y > 0)
        content.contentY = navigation.mapToItem(content.contentItem, 0, 0).y
        expectText("Local 0")
        verify(!find("syncBook0").enabled)
        expectNoText("Local 12")
        tap("syncNext")
        expectText("Local 12")
        expectNoText("Local 0")
        compare(root.backend.uploads, 0)
    }

    function test_readingTimeNeedsSeparateConsent() {
        const toggle = find("syncSessions")
        verify(toggle.visible)
        verify(!toggle.checked)
        expectNoText(/discards pending sessions/)
        verify(!find("sessionStatus").visible)
        tap("syncSessions")
        expectText("Waiting for a reading session · Pending 0")
        verify(!find("retrySessions").visible)
        root.backend.syncSessionStatus = "position"
        root.backend.syncSessionCount = 1
        expectText(/discards pending sessions/)
        expectText("Reading time saved. Waiting for the reader to save the position. · Pending 1")
        root.backend.syncSessionStatus = "conflict"
        expectText(/Reading time saved on this device.*Resolve the position conflict/)
        verify(!find("retrySessions").enabled)
        root.backend.syncSessionStatus = "error"
        root.backend.syncSessionCount = 2
        root.backend.syncSessionSeconds = 15
        expectText("Could not send reading time · Last session 15 s · Pending 2")
        tap("retrySessions")
        compare(root.backend.retries, 1)
        compare(root.backend.uploads, 0)
        root.backend.syncSessionStatus = "sending"
        verify(!find("retrySessions").enabled)
        root.backend.syncSessionStatus = "sent"
        root.backend.syncSessionCount = 0
        expectNoText(/discards pending sessions/)
        expectText("Reading time sent · Last session 15 s · Pending 0")
        root.backend.syncSessionStatus = "no-progress"
        expectText("Session skipped. No confirmed progress. · Last session 15 s · Pending 0")
        verify(!find("retrySessions").visible)
        tap("syncSessions")
        verify(!root.backend.syncSessions)
        verify(root.backend.syncEnabled)
        root.backend.syncEnabled = false
        verify(!toggle.visible)
        expectNoText(/discards pending sessions/)
    }

    function test_deviceStartupIndependentOfAccount() {
        root.backend.syncEnabled = false
        const toggle = find("epubStartup")
        verify(!find("epubStartupInfo").visible)
        verify(toggle.visible && toggle.enabled && !toggle.checked)
        tap("epubStartup")
        verify(toggle.checked)
        expectText(/Restart the device/)
        verify(!root.backend.syncEnabled && !root.backend.syncSessions)
        compare(root.backend.uploads, 0)
        compare(root.backend.opens, 0)
        root.backend.startupFailure = "conflict"
        tap("epubStartup")
        verify(toggle.checked)
        expectText(/Check extensions.cfg/)
        root.backend.startupFailure = ""
        tap("epubStartup")
        verify(!toggle.checked)
        root.visible = false
        root.backend.startup = "on"
        root.visible = true
        verify(toggle.checked)
        root.visible = false
        root.backend.startup = "missing"
        root.visible = true
        verify(!toggle.enabled)
        expectText(/EPUB starter is unavailable/)
        root.visible = false
        root.backend.startup = "on-missing"
        root.visible = true
        verify(toggle.enabled && toggle.checked)
        expectText(/EPUB starter is unavailable/)
        root.visible = false
        root.backend.startup = "handler-conflict"
        root.visible = true
        verify(!toggle.enabled)
        expectText(/Your file was kept/)
        root.visible = false
        root.backend.startup = "on-handler-conflict"
        root.visible = true
        verify(toggle.enabled && toggle.checked)
        expectText(/Your file was kept/)
    }

    function test_loggingIsIndependentOfSync() {
        root.backend.syncEnabled = false
        expectNoText(/pbookorbit-sync.log/)
        tap("syncLogging")
        expectText(/pbookorbit-sync.log/)
        verify(root.backend.syncLogging)
        verify(!root.backend.syncEnabled)
        tap("syncLogging")
        verify(!root.backend.syncLogging)
    }

    function test_longPositionsCanBeReadWithLargeText() {
        textSettings(200, true, true)
        root.backend.syncLocal = "epubcfi(/6/4!/4" + "/22".repeat(150) + "/1:283)"
        expectText(root.backend.syncLocal)
        tryVerify(() => textItems(root.backend.syncLocal)[0].lineCount > 1)
        // Keep the viewport short enough to require paging even with compact fonts.
        root.height = 420
        const content = root.pageButtons.list
        tryVerify(() => content.contentHeight > content.height)
        verify(root.pageButtons.visible)
        root.pageButtons.page(1)
        verify(content.contentY > 0)
    }
}
