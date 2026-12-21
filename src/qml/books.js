.pragma library

// A book's records, versions and files, worked out from its list entry and what Downloads
// (passed in) says is on the device. A version is {bookId, fileId, format, sizeBytes, kind,
// book}, as the list entry's variants and DownloadDialog's options are. Bindings that use
// these read downloads.revision too, so they're worked out again as downloads arrive or go.

// The ids of the book's records, each once: its versions' (the ebook's first, as the
// variants are sorted), then its own if no version is from it, then its other editions'
function recordIds(book) {
    const ids = []
    for (const variant of book.variants || []) {
        if (ids.indexOf(variant.bookId) < 0)
            ids.push(variant.bookId)
    }
    if (book.id !== undefined && ids.indexOf(book.id) < 0)
        ids.push(book.id)
    for (const id of book.editionIds || []) {
        if (ids.indexOf(id) < 0)
            ids.push(id)
    }
    return ids
}

// The book's records in recordIds' order: the list entry for its own, the stored record
// for any other version's (e.g. an audiobook's). Not those of versions still to be looked
// up, which have no record yet.
function records(book) {
    return recordIds(book).map(id => id === book.id ? book : (book.variants.find(v => v.bookId === id && v.book) || {}).book)
                          .filter(record => record !== undefined)
}

// The first of the book's records with a file on the device, or undefined
function recordOnDevice(book, downloads) {
    return recordIds(book).find(id => downloads.isOnDevice(id))
}

// Whether a version is on the device: its kind, or any file of its record for one with no
// kind
function versionOnDevice(version, downloads) {
    return version.kind ? downloads.kindsOnDevice(version.bookId).indexOf(version.kind) >= 0
                        : downloads.isOnDevice(version.bookId)
}

// The versions a download could fetch: the book's versions, those still to be looked up
// included (see DownloadDialog), or else the file Downloads would pick, as a version with
// no kind. Empty if the book has no file.
function versions(book, downloads) {
    const variants = book.variants || []
    if (variants.length > 0 || book.id === undefined)
        return variants
    const file = downloads.fileToDownload(book)
    return file.format === undefined ? []
         : [{ bookId: book.id, fileId: file.id, format: file.format, sizeBytes: file.sizeBytes,
              kind: "", book: book }]
}

// Formats of the book's files on the device, e.g. ["epub", "m4b"]
function formatsOnDevice(book, downloads) {
    let formats = []
    for (const id of recordIds(book))
        formats = formats.concat(downloads.formatsOnDevice(id))
    return formats
}

// A version's name, "Ebook" or "Audiobook", from its kind
function kindName(kind) {
    return kind === "audiobook" ? qsTr("Audiobook", "@Audiobook") : qsTr("Ebook")
}

// Which versions are on the device, the ebook first: ["ebook", "audiobook"], or fewer
function kindsOnDevice(book, downloads) {
    let kinds = []
    for (const id of recordIds(book))
        kinds = kinds.concat(downloads.kindsOnDevice(id))
    return ["ebook", "audiobook"].filter(kind => kinds.indexOf(kind) >= 0)
}

// What Open with opens: {bookId, format, apps} for a file on the device in a format the
// system has apps for, else the same plus option, a version to download first, and book. Only
// versions not already on the device are offered for download. With a kind, only that
// version counts. null if there's nothing to open.
function openWithTarget(book, downloads, kind) {
    if (book.id === undefined)
        return null
    const offered = versions(book, downloads).filter(version => !kind || version.kind === kind)
    const ids = kind ? offered.map(version => version.bookId) : recordIds(book)
    for (const id of ids) {
        for (const format of downloads.formatsOnDevice(id)) {
            if (kind && downloads.kindOf(format) !== kind)
                continue
            const apps = downloads.appsFor(format)
            if (apps.length > 0)
                return { bookId: id, format: format, apps: apps }
        }
    }
    for (const version of offered) {
        const apps = versionOnDevice(version, downloads) ? [] : downloads.appsFor(version.format)
        if (apps.length > 0)
            return { bookId: version.bookId, format: version.format, apps: apps, option: version, book: book }
    }
    return null
}

// Which of a kind's editions (from bookOrbit.editions()) a book starts on: one on the device, else
// the book's own (ownId) if it has that kind, else the first. undefined if none has it.
function startingEdition(editions, kind, ownId, downloads) {
    const ofKind = editions.filter(e => e.kinds.indexOf(kind) >= 0)
    return ofKind.find(e => downloads.kindsOnDevice(e.bookId).indexOf(kind) >= 0)
        || ofKind.find(e => e.bookId === ownId) || ofKind[0]
}
