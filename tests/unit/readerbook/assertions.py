"""Synthetic eighth spine item with two nested element IDs."""
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

items = ''.join(f'<item id="c{i}" href="{i}.xhtml" media-type="application/xhtml+xml"/>' for i in range(8))
order = ''.join(f'<itemref idref="c{i}"/>' for i in range(8))
with ZipFile(Path(__file__).with_name('assertions.epub'), 'w') as archive:
    archive.writestr(ZipInfo('mimetype'), 'application/epub+zip')
    def put(path, xml):
        archive.writestr(ZipInfo(path), xml, compress_type=ZIP_DEFLATED)
    put('META-INF/container.xml', '<container><rootfiles><rootfile full-path="main.opf"/></rootfiles></container>')
    put('main.opf', f'<package><metadata/><manifest>{items}</manifest><spine>{order}</spine></package>')
    for i in range(8):
        text = '<section id="section-a"><p/><div><p/><p id="part-b"><b>AB</b></p></div></section>' if i == 7 else '<p>X</p>'
        put(f'{i}.xhtml', f'<html><head/><body>{text}</body></html>')
