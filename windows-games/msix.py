#!/usr/bin/env python3
"""Packs a folder as an MSIX without Windows: a zip with the hash of every 64 KB in a list. It has no signature: the
Microsoft Store puts its own on it, and Windows installs one that did not come from there only after somebody signs it.
  msix.py FOLDER OUT.msix"""
import base64, hashlib, os, sys, zlib, zipfile
from xml.sax.saxutils import quoteattr
folder, out = sys.argv[1:]
BLOCK = 65536
TYPES = {'exe': 'application/x-msdownload', 'dll': 'application/x-msdownload', 'png': 'image/png', 'txt': 'text/plain', 'xml': 'application/vnd.ms-appx.manifest+xml'}
names = sorted(os.path.relpath(os.path.join(d, f), folder) for d, _, fs in os.walk(folder) for f in fs)
names.sort(key=lambda n: n == 'AppxManifest.xml')  # the manifest comes after what it speaks of
blocks = []
with zipfile.ZipFile(out, 'w', zipfile.ZIP_STORED) as z:
    def add(name, data):
        i = zipfile.ZipInfo(name.replace(os.sep, '/'), (2026, 1, 1, 0, 0, 0))
        z.writestr(i, data)
        return 30 + len(i.filename.encode())
    for n in names:
        data = open(os.path.join(folder, n), 'rb').read()
        head = add(n, data)
        parts = ''.join('<Block Hash="%s"/>' % base64.b64encode(hashlib.sha256(data[k:k + BLOCK]).digest()).decode() for k in range(0, len(data), BLOCK))
        blocks.append('<File Name=%s Size="%d" LfhSize="%d">%s</File>' % (quoteattr(n.replace('/', '\\')), len(data), head, parts))
    add('AppxBlockMap.xml', ('<?xml version="1.0" encoding="UTF-8" standalone="no"?>\r\n<BlockMap xmlns="http://schemas.microsoft.com/appx/2010/blockmap" HashMethod="http://www.w3.org/2001/04/xmlenc#sha256">%s</BlockMap>' % ''.join(blocks)).encode())
    kinds = sorted({n.rsplit('.', 1)[1].lower() for n in names})
    add('[Content_Types].xml', ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">%s<Override PartName="/AppxBlockMap.xml" ContentType="application/vnd.ms-appx.blockmap+xml"/></Types>' % ''.join('<Default Extension="%s" ContentType="%s"/>' % (k, TYPES[k]) for k in kinds)).encode())
