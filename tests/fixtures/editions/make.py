#!/usr/bin/env python3
"""Writes the linked editions fixtures: two libraries whose books include linked editions,
their lists as BookOrbit gives them with and without collapseLinked, every book's details,
and routes.json, which FakeServer.respondFrom() and the drive server (tests/drive) load.
Every file comes from the table of books below, so they agree with each other.
Run it from anywhere after changing it: python3 tests/fixtures/editions/make.py"""

import json
import pathlib

HERE = pathlib.Path(__file__).parent
API = "/api/v1"
LIBRARIES = {1: "Books", 2: "Audiobooks"}
AUDIO_FORMATS = {"m4b", "mp3", "m4a", "opus", "ogg", "flac"}
SIZES = {"epub": 1950000, "pdf": 5200000, "m4b": 500000000, "mp3": 610000000}

# The books, in title order. A file's id is the book's id followed by 1, or 2 for a second
# file. A book in a link group has group, and lead if it's the group's lead.
BOOKS = [
    dict(id=43, title="Der Wüstenplanet", author="Frank Herbert", series="Dune", library=1,
         formats=["epub"], group=7, publisher="Heyne", year=1967, language="de"),
    dict(id=1, title="Dune", author="Frank Herbert", series="Dune", library=1, formats=["epub"],
         group=7, publisher="Chilton Books", year=1965, progress=30,
         lastReadAt="2026-12-01T20:00:00.000Z"),
    dict(id=40, title="Dune", author="Frank Herbert", series="Dune", library=2, formats=["m4b"],
         group=7, publisher="Macmillan Audio", year=2006, narrators=["Scott Brick", "Simon Vance"]),
    dict(id=41, title="Dune", author="Frank Herbert", series="Dune", library=1, formats=["epub"],
         group=7, lead=True, edition="50th Anniversary", publisher="Ace", year=2015),
    dict(id=42, title="Dune", author="Frank Herbert", series="Dune", library=1, formats=["pdf"],
         group=7, publisher="Ace", year=1990),
    dict(id=44, title="Dune", author="Frank Herbert", series="Dune", library=2, formats=["mp3"],
         group=7, edition="Full Cast", publisher="Audio Renaissance", year=2007,
         narrators=["Scott Brick", "Simon Vance", "Euan Morton"]),
    dict(id=20, title="Dungeon Crawler Carl", author="Matt Dinniman", series="Dungeon Crawler Carl",
         library=1, formats=["epub"], group=3, lead=True, publisher="Ace", year=2020),
    dict(id=21, title="Dungeon Crawler Carl", author="Matt Dinniman", series="Dungeon Crawler Carl",
         library=1, formats=["m4b"], group=3, publisher="Soundbooth Theater", year=2020,
         narrators=["Jeff Hays"]),
    dict(id=50, title="Hyperion", author="Dan Simmons", series="Hyperion Cantos", library=1,
         formats=["epub"], publisher="Doubleday", year=1989),
    dict(id=30, title="Project Hail Mary", author="Andy Weir", library=1, formats=["epub", "m4b"],
         publisher="Ballantine Books", year=2021),
]
BY_ID = {book["id"]: book for book in BOOKS}
SERIES = [(1, "Dune"), (2, "Dungeon Crawler Carl"), (3, "Hyperion Cantos")]
# The body the Series view's books of Dune ask for, as far as matching it needs
DUNE_SERIES_MATCH = {"filter": {"rules": [{"field": "series", "value": ["Dune"]}]},
                     "sort": [{"field": "seriesIndex"}]}


def media_kind(formats):
    return "audiobook" if formats[0] in AUDIO_FORMATS else "ebook"


def files(book):
    return [{"id": book["id"] * 10 + n, "format": f, "role": "primary" if n == 1 else "content",
             "sizeBytes": SIZES[f], "filename": f"{book['title']} - {book['author']}.{f}"}
            for n, f in enumerate(book["formats"], 1)]


def others(book):
    return [b for b in BOOKS if b is not book and "group" in book and b.get("group") == book["group"]]


def item(book):
    entry = {
        "id": book["id"], "libraryId": book["library"], "title": book["title"],
        "authors": [book["author"]], "seriesName": book.get("series"),
        "seriesIndex": 1 if "series" in book else None, "hasCover": True,
        "readingProgress": book.get("progress"), "readStatus": {"status": "reading"} if "progress" in book else None,
        "addedAt": "2026-01-03T10:00:00.000Z",
        "files": [{k: f[k] for k in ("id", "format", "role", "sizeBytes")} for f in files(book)],
    }
    linked = sorted(others(book), key=lambda b: b["id"])
    if linked:
        entry["linked"] = {
            "groupId": book["group"],
            "books": [{"bookId": b["id"], "libraryId": b["library"], "formats": b["formats"],
                       "mediaKind": media_kind(b["formats"])} for b in linked],
            "memberCount": len(linked) + 1,
        }
    return entry


def summary(book):
    return {
        "bookId": book["id"], "libraryId": book["library"], "libraryName": LIBRARIES[book["library"]],
        "title": book["title"], "formats": book["formats"], "mediaKind": media_kind(book["formats"]),
        "status": "present", "isLead": book.get("lead", False), "editionName": book.get("edition"),
        "publisher": book["publisher"], "publishedYear": book["year"], "originalPublishedYear": 1965
        if book.get("series") == "Dune" else book["year"], "narrators": book.get("narrators", []),
        "coverUpdatedAt": "2026-01-03T10:00:00.000Z",
        "progress": {"percentage": book["progress"], "finished": book["progress"] >= 100} if "progress" in book else None,
        "lastReadAt": book.get("lastReadAt"),
    }


def details(book):
    result = {
        "id": book["id"], "libraryId": book["library"], "title": book["title"],
        "authors": [book["author"]], "seriesName": book.get("series"),
        "seriesIndex": 1 if "series" in book else None, "hasCover": True, "coverSource": "embedded",
        "addedAt": "2026-01-03T10:00:00.000Z", "publishedDate": f"{book['year']}-08-01",
        "pageCount": 412, "language": book.get("language", "en"), "publisher": book["publisher"],
        "genres": ["Science Fiction"], "description": f"<p>{book['title']}.</p>", "files": files(book),
    }
    if "group" in book:
        result.update({
            "linkGroupId": book["group"], "linkIsLead": book.get("lead", False),
            "linkedBooks": [summary(b) for b in sorted(others(book), key=lambda b: b["id"])],
            "linkSelf": summary(book),
        })
    return result


def representative(members):
    """BookOrbit's card for the members that match: the one read last, then the lead,
    then the lowest id"""
    read = [b for b in members if b.get("lastReadAt")]
    if read:
        return max(read, key=lambda b: b["lastReadAt"])
    return next((b for b in members if b.get("lead")), min(members, key=lambda b: b["id"]))


def folded(books):
    cards, seen = [], set()
    for book in books:
        if "group" not in book:
            cards.append(book)
        elif book["group"] not in seen:
            seen.add(book["group"])
            cards.append(representative([b for b in books if b.get("group") == book["group"]]))
    return cards


def page(books):
    return {"items": [item(b) for b in books], "total": len(books), "page": 0, "size": 40}


def buckets(books):
    result = []
    for index, book in enumerate(books):
        key = book["title"][0].lower()
        if not result or result[-1]["key"] != key:
            result.append({"key": key, "label": key.upper(), "index": index})
    return {"buckets": result, "total": len(books), "kind": "letter"}


def write(name, data):
    path = HERE / name
    path.parent.mkdir(exist_ok=True)
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n")
    return "editions/" + name


def main():
    routes = [
        {"method": "POST", "path": API + "/auth/refresh", "fixture": "auth/refresh-success.json"},
        {"method": "GET", "path": API + "/user-preferences/theme",
         "fixture": write("theme.json", {"settings": None})},
        {"method": "GET", "path": API + "/libraries", "fixture": write("libraries.json", [
            {"id": i, "name": n, "bookCount": sum(b["library"] == i for b in BOOKS)}
            for i, n in LIBRARIES.items()])},
        {"method": "GET", "path": API + "/series", "fixture": write("series.json", {"items": [
            {"id": i, "name": n, "bookCount": len(members), "workCount": len(folded(members)),
             "readCount": 0, "authors": [members[0]["author"]], "coverBookIds": [folded(members)[0]["id"]],
             "lastAddedAt": "2026-01-03 10:00:00+00"}
            for i, n in SERIES for members in [[b for b in BOOKS if b.get("series") == n]]],
            "total": len(SERIES)})},
    ]

    authors = sorted({b["author"] for b in BOOKS}, key=lambda a: a.split()[-1])
    routes.append({"method": "GET", "path": API + "/authors", "fixture": write("authors.json", {"items": [
        {"id": i, "name": a, "sortName": ", ".join(reversed(a.rsplit(" ", 1))),
         "bookCount": len(members), "workCount": len(folded(members)),
         "lastAddedAt": "2026-01-03 10:00:00+00", "imageUrl": None}
        for i, a in enumerate(authors, 1) for members in [[b for b in BOOKS if b["author"] == a]]],
        "total": len(authors)})})

    def lists(path, name, books, match=None, jump=True):
        for fold in (False, True):
            shown = folded(books) if fold else books
            suffix = "-folded" if fold else ""
            want = dict(match or {}, **({"collapseLinked": True} if fold else {}))
            extra = {"match": want} if want else {}
            routes.append({"method": "POST", "path": path,
                           "fixture": write(f"{name}{suffix}.json", page(shown)), **extra})
            if jump:
                routes.append({"method": "POST", "path": path + "/jump-buckets",
                               "fixture": write(f"{name}-jump-buckets{suffix}.json", buckets(shown)), **extra})

    for library, name in LIBRARIES.items():
        lists(f"{API}/libraries/{library}/books", name.lower(), [b for b in BOOKS if b["library"] == library])
    lists(API + "/books/query", "every-library", BOOKS, jump=False)
    lists(API + "/books/query", "dune-series", [b for b in BOOKS if b.get("series") == "Dune"],
          DUNE_SERIES_MATCH, jump=False)

    for book in BOOKS:
        routes.append({"method": "GET", "path": f"{API}/books/{book['id']}",
                       "fixture": write(f"details/{book['id']}.json", details(book))})
        routes.append({"method": "GET", "path": f"{API}/books/{book['id']}/thumbnail", "fixture": "covers/tall.png"})
        for file in files(book):
            routes.append({"method": "GET", "path": f"{API}/books/files/{file['id']}/download",
                           "fixture": "files/book.m4b" if file["format"] in AUDIO_FORMATS else "files/book.epub",
                           "fileName": file["filename"]})

    write("routes.json", routes)


if __name__ == "__main__":
    main()
