import QtQuick
import QtTest
import "../helpers"

AppTestCase {
    name: "EpubStartup"

    function test_enableAndRestoreFromTheProgressPage() {
        openLibrary(undefined, undefined, {epubSetup: true})
        const config = "system/config/extensions.cfg"
        const original = testApp.fileText(config)
        compare(original, "pdf:custom\nepub:@EPUB_file:1:other.app:ICON_EPUB")
        tap("menuButton")
        tap("readingProgress")
        const page = find("readerSyncPage")
        const toggle = find("epubStartup", page)
        verify(toggle.enabled && !toggle.checked)
        tap("epubStartup", page)
        verify(toggle.checked)
        compare(testApp.fileText(config), original.replace("other.app", "pbo-epub.app,other.app"))
        verify(!find("syncSwitch", page).checked)
        tap("backButton", page)
        tap("menuButton")
        tap("readingProgress")
        verify(toggle.checked)
        tap("epubStartup", page)
        verify(!toggle.checked)
        compare(testApp.fileText(config), original)
        compare(inkview.openedBooks.length, 0)
    }
}
