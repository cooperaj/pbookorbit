import QtQuick
import "../helpers"

// The app in the device's language: German on a device set to German, English on one set
// to anything the app has no translation for. Its own texts follow it, and so do dates,
// sizes and plurals; folder names and the server's errors stay as they are. The other
// tests run in English.
AppTestCase {
    name: "Language"

    // English again, for the tests after
    function cleanup() {
        testApp.reset()
    }

    function test_aGermanDeviceShowsTheAppInGerman() {
        openLibrary(undefined, undefined, {language: "de"})
        bookRow("Dune")

        expectText("Bibliothek")
        expectText("Sammlungen")
        compare(find("sortButton", find("bookList")).text, "Nach Titel")
    }

    // The sizes have a decimal comma; the folder keeps its name on the device
    function test_theDownloadOfferIsInGerman() {
        openLibrary("libraries/downloads.json", "libraries/downloads-jump-buckets.json", {language: "de"})

        mouseClick(bookRow("Dune"))

        expectText("EPUB, 1,9 MB in den Ordner Books herunterladen und öffnen?\n\n8,0 GB frei")
        tapText("Abbrechen")
        expectNoText("Abbrechen")
    }

    // "de_DE", as some firmware may give it, is German too
    function test_aRegionalLanguageUsesItsLanguage() {
        openLibrary(undefined, undefined, {language: "de_DE"})
        bookRow("Dune")

        expectText("Bibliothek")
    }

    function test_aLanguageWithoutATranslationIsEnglish() {
        openLibrary(undefined, undefined, {language: "xx"})
        bookRow("Dune")

        expectText("Library")
        compare(find("sortButton", find("bookList")).text, "By Title")
    }

    // The app's C++ texts, plurals and date formats are in the translation too
    function test_theTranslationCoversEveryKindOfText() {
        testApp.reset({}, {language: "de"})

        compare(qsTranslate("Session", "No connection"), "Keine Verbindung")
        compare(qsTranslate("bookrecords", "%1% read").arg(19), "19 % gelesen")
        compare(qsTranslate("GroupRow", "%n book(s)", "", 1), "1 Buch")
        compare(qsTranslate("GroupRow", "%n book(s)", "", 3), "3 Bücher")
        compare(qsTranslate("format", "dd/MM/yyyy"), "dd.MM.yyyy")
    }

    // English has a translation for its plurals only
    function test_englishPluralsComeFromItsTranslation() {
        testApp.reset()

        compare(qsTranslate("GroupRow", "%n book(s)", "", 1), "1 book")
        compare(qsTranslate("GroupRow", "%n book(s)", "", 0), "0 books")
        compare(qsTranslate("FindBooksDialog", "%n other(s) couldn't be matched.", "", 2), "2 others couldn't be matched.")
    }
}
