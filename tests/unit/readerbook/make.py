"""Small synthetic EPUB. Two chapters, five UTF-16 units each."""
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

with ZipFile(Path(__file__).with_name('sample.epub'), 'w') as archive:
    archive.writestr(ZipInfo('mimetype'), 'application/epub+zip')
    for path, data in {
        'META-INF/container.xml': '<container><rootfiles><rootfile full-path="Book/main.opf"/></rootfiles></container>',
        'Book/main.opf': '''<package><metadata/><manifest>
            <item id="b" href="b.xhtml" media-type="application/xhtml+xml"/>
            <item id="a" href="a%201.xhtml" media-type="application/xhtml+xml"/>
            </manifest><spine><itemref idref="a"/><itemref idref="b"/></spine></package>''',
        'Book/a 1.xhtml': '<!DOCTYPE html><html><head/><body><p><b>AB</b>C<a/>\nD</p></body></html>',
        'Book/b.xhtml': '<html><head/><body><p>X😀&amp;Y</p></body></html>',
    }.items():
        archive.writestr(ZipInfo(path), data, compress_type=ZIP_DEFLATED)
