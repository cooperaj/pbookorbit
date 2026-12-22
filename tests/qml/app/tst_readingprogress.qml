import QtQuick
import "../helpers"

AppTestCase {
    name: "ReadingProgress"

    function test_signedOutHasNoSyncMenu() {
        open()
        tap("menuButton")
        verify(!find("readingProgress").visible)
    }

    function test_syncStartsOffAndCanBeEnabledAndDisabled() {
        openLibrary()
        tap("menuButton")
        tap("readingProgress")
        const page = find("readerSyncPage")
        verify(page.visible)
        verify(!find("headerMenu").visible)
        verify(!find("syncSwitch", page).checked)
        verify(find("epubStartup", page).visible)
        verify(!find("syncNow", page).visible)

        tap("syncSwitch", page)
        tryVerify(() => find("syncNow", page).visible)
        verify(find("syncSessions", page).visible)
        verify(!find("syncSessions", page).checked)
        tap("syncSessions", page)
        tryVerify(() => find("sessionStatus", page).visible)
        tap("backButton", page)
        verify(!page.visible)

        tap("menuButton")
        tap("readingProgress")
        verify(find("syncSwitch", page).checked)
        verify(find("syncSessions", page).checked)
        tap("syncSwitch", page)
        tryVerify(() => !find("syncNow", page).visible)
        verify(!find("syncSessions", page).visible)
        tap("syncSwitch", page)
        tryVerify(() => find("syncSessions", page).visible)
        verify(!find("syncSessions", page).checked)
        tap("syncSwitch", page)
        compare(inkview.openedBooks.length, 0)
    }
}
