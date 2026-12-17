import QtQuick
import "format.js" as Format

// Finds books on the device that are in the BookOrbit library (see BookFinder) and marks
// them as downloaded, then says how many. Unsure matches aren't offered yet (they need a
// list to review, see TODO.md), so they count as not matched. offer() asks first, after
// the first sign-in; search() starts immediately, from the menu.
SystemDialog {
    id: dialog
    // Asking whether to search, before starting
    property bool offering: false
    property int fileCount: 0
    readonly property string step: offering ? "offer" : bookFinder.state

    function offer() {
        fileCount = bookFinder.unrecordedCount()
        offering = true
        visible = true
    }

    function search() {
        offering = false
        visible = true
        bookFinder.start()
    }

    function close() {
        if (bookFinder.state === "searching")
            bookFinder.cancel()
        offering = false
        visible = false
    }

    heading: step === "offer" ? qsTr("Find your books?")
             : step === "searching" ? qsTr("Finding your books")
             : step === "failed" ? qsTr("Couldn't find your books")
             : qsTr("Your books")

    message: {
        if (step === "offer")
            return qsTr("There are %n book(s) on this device already. Find the ones in your BookOrbit library, so they show as downloaded? You can do this later from the menu.",
                        "", fileCount)
        if (step === "searching")
            return qsTr("Looking through your library…  %1%").arg(bookFinder.percent)
        if (step === "failed")
            return bookFinder.error
        const found = bookFinder.foundCount
        const others = bookFinder.notFoundCount + bookFinder.unsure.length
        if (found === 0)
            return others === 0 ? qsTr("Every book on this device is already listed.")
                                : qsTr("None of the books on this device could be matched to your BookOrbit library.")
        return qsTr("Found %n book(s) from your BookOrbit library, now listed as downloaded.", "", found)
               + (others === 0 ? "" : " " + qsTr("%n other(s) couldn't be matched.", "", others))
    }

    icon: step === "failed" ? "icon_error" : "icon_question"
    percent: step === "searching" ? bookFinder.percent : -1
    buttons: step === "offer" ? [[qsTr("Not now"), "close"], [qsTr("Find books"), "search"]]
             : step === "searching" ? [[qsTr("Cancel"), "close"]]
             : step === "failed" ? [[qsTr("Close"), "close"], [qsTr("Try again"), "search"]]
             : [[qsTr("OK"), "close"]]

    onPressed: (action) => {
        if (action === "search")
            search()
        else
            close()
    }
}
