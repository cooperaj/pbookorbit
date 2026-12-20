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

// The book's versions whose file is known. The others, from linked editions, need their
// edition's details first.
function knownVersions(book) {
    return (book.variants || []).filter(v => v.fileId !== undefined)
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

// The versions a download could fetch: the book's known versions, or else the file
// Downloads would pick, as a version with no kind. Empty if the book has no file.
function versions(book, downloads) {
    const variants = knownVersions(book)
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
// system has apps for, else the same plus option, a version to download first. Only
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
            return { bookId: version.bookId, format: version.format, apps: apps, option: version }
    }
    return null
}

// A book as one of its editions, from its details: BookOrbit's linkSelf, or for servers
// without it the same worked out from the details, as the web client's
// selfEditionSummary() does
function selfEdition(details, isAudioFormat) {
    if (details.linkSelf)
        return details.linkSelf
    const formats = []
    for (const file of details.files || []) {
        const format = (file.format || "").toLowerCase()
        if (format && (file.role === "primary" || file.role === "content") && formats.indexOf(format) < 0)
            formats.push(format)
    }
    const year = parseInt((details.publishedDate || "").slice(0, 4))
    return {bookId: details.id, libraryId: details.libraryId, libraryName: details.libraryName || "",
            title: details.title, formats: formats,
            mediaKind: formats.length > 0 && isAudioFormat(formats[0]) ? "audiobook" : "ebook",
            isLead: details.linkIsLead || false, editionName: details.editionName || null,
            publisher: details.publisher || "", publishedYear: isNaN(year) ? null : year,
            narrators: details.narrators || []}
}

// Every edition of a book's work, the book's own included, from its details (linkSelf and
// linkedBooks), in BookOrbit's order: the main edition, then those read, most recent first,
// then ebooks before audiobooks, newest first. Each is {bookId, label, formats, kinds},
// labelled as BookOrbit does: its edition name, else an audiobook's narrator, else
// publisher and year, else its library, with the library added where two would read the
// same. kinds are "ebook" and "audiobook" as its formats have them. Empty for a book with
// no other editions. isAudioFormat(format) says whether a format is an audiobook's.
function editions(details, isAudioFormat) {
    if ((details.linkedBooks || []).length === 0)
        return []
    const all = [selfEdition(details, isAudioFormat)].concat(details.linkedBooks)
    const audioOnly = e => (e.formats || []).length > 0 && e.formats.every(isAudioFormat)

    const base = e => {
        const name = (e.editionName || "").trim()
        if (name)
            return name
        const narrator = (e.narrators || []).map(n => n.trim()).find(n => n)
        if (narrator && audioOnly(e))
            return narrator
        const publisher = (e.publisher || "").trim()
        const year = e.publishedYear ?? null
        if (publisher && year !== null)
            return publisher + " · " + year
        if (publisher)
            return publisher
        if (year !== null)
            return String(year)
        return e.libraryName || ""
    }
    const counts = {}
    for (const e of all) {
        const key = base(e).toLowerCase()
        counts[key] = (counts[key] || 0) + 1
    }

    const readRank = e => e.lastReadAt ? 0 : e.progress && e.progress.finished ? 1 : 2
    const sorted = all.slice().sort((a, b) => {
        if (!!a.isLead !== !!b.isLead)
            return a.isLead ? -1 : 1
        if (readRank(a) !== readRank(b))
            return readRank(a) - readRank(b)
        if (a.lastReadAt && b.lastReadAt && a.lastReadAt !== b.lastReadAt)
            return Date.parse(b.lastReadAt) - Date.parse(a.lastReadAt)
        if (audioOnly(a) !== audioOnly(b))
            return audioOnly(a) ? 1 : -1
        const aYear = a.publishedYear ?? null, bYear = b.publishedYear ?? null
        if (aYear !== bYear)
            return aYear === null ? 1 : bYear === null ? -1 : bYear - aYear
        return a.bookId - b.bookId
    })
    return sorted.map(e => {
        const label = base(e)
        const collides = counts[label.toLowerCase()] > 1 && label !== e.libraryName
        const formats = e.formats || []
        const kinds = []
        for (const format of formats) {
            const kind = isAudioFormat(format) ? "audiobook" : "ebook"
            if (kinds.indexOf(kind) < 0)
                kinds.push(kind)
        }
        return {bookId: e.bookId, label: collides ? label + " · " + e.libraryName : label,
                formats: formats, kinds: kinds}
    })
}

// Which of a kind's editions (from editions()) a book starts on: one on the device, else
// the book's own (ownId) if it has that kind, else the first. undefined if none has it.
function startingEdition(editions, kind, ownId, downloads) {
    const ofKind = editions.filter(e => e.kinds.indexOf(kind) >= 0)
    return ofKind.find(e => downloads.kindsOnDevice(e.bookId).indexOf(kind) >= 0)
        || ofKind.find(e => e.bookId === ownId) || ofKind[0]
}
