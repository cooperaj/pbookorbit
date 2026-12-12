# Translating PBookOrbit

PBookOrbit shows itself in the device's language when it has a translation for it, and
in English otherwise. It has English and German.

## How it works

The texts are marked with `qsTr()` in QML and `tr()` (or `QCoreApplication::translate()`)
in C++. Their translations are Qt `.ts` files in `translations/`, one per language:
`pbookorbit_de.ts` is German. The build compiles them with the SDK's `lrelease` and builds
them into the app (`src/translations.pri`).

At startup `main.cpp` asks inkview for the language (`currentLang()`, e.g. `de`) and
`translations::use()` (`src/ui/translations.cpp`) loads its translation. A language given
with a region, like `pt_BR`, uses `pt`'s. It also sets Qt's default locale, which gives the
decimal comma in German file sizes. Qt's own translation (`qtbase_<language>.qm`) is loaded
too, where the device has it, for the texts Qt makes, such as file errors.

English has a `.ts` file only for its plurals: the code says `"%n book(s)"`, and
`pbookorbit_en.ts` turns that into "1 book" and "2 books".

Some texts are left as they are:

- The `Books` and `Audio Books` folder names, which are real folders on the device
- Errors from the BookOrbit server, which come in its language
- Dates as section labels in date-sorted lists (`2026/10/23`), which match the system's
  library

## Writing texts in the code

- Mark every text the user sees. Write whole sentences with placeholders, not pieces
  joined together, since other languages put the words in another order:
  `qsTr("Download %1 to the %2 folder and open it?").arg(file, folder)`.
- For numbers of things use `%n` and the number as the third argument:
  `qsTr("%n book(s)", "", count)`. Then add its English forms to `pbookorbit_en.ts`.
- If a word means different things in one file, say which with the second argument:
  `qsTr("Series", "a series' books, in the toolbar")`.
- Don't compare shown texts in code. Keep a key beside the text, as the content type
  menu does (`["ebook", qsTr("Ebooks"), ...]`).
- Texts made in C++ before `translations::use()` runs stay English, so make them in
  functions rather than as static constants (see `Session::noConnection()`).

## Updating a translation

After changing texts in the code, run

```sh
make translations
```

which runs the SDK's `lupdate` in the build container and adds the new texts to every
`.ts` file, marked unfinished, and drops texts the code no longer has. Translate them
with Qt Linguist, or in a text editor between `<translation>` tags, and remove
`type="unfinished"`. An unfinished text shows in English.

## Adding a language

1. Copy `translations/pbookorbit_de.ts` to `pbookorbit_<code>.ts`, with the code inkview
   gives for the language (`fr`, `es`, …), and set `language="<code>"` in its `<TS>` tag.
2. Add it to `TRANSLATIONS` in `src/translations.pri`.
3. Run `make translations`, then translate every text. Plurals get as many forms as the
   language has.
4. Add a test like `tests/qml/app/tst_language.qml`'s for German.
