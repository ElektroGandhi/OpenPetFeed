#!/usr/bin/env python3
"""Packs the web app for the firmware: web_pack.py <web/index.html> <out dir>

Writes app.tag (8 hex digits, SHA-256 of the source) and index.html.gz with @APP@ replaced by that tag. The board sends
the tag as ETag and in /api/state (`app`); the app compares it with its own and renews itself after an update."""
import gzip
import hashlib
import pathlib
import sys

MARK = b'@APP@'


def tag_of(html):
    return hashlib.sha256(html).hexdigest()[:8]


def main(src, out):
    html = pathlib.Path(src).read_bytes()
    if html.count(MARK) != 1:
        sys.exit(f'{src}: {MARK.decode()} must appear exactly once')
    tag, out = tag_of(html), pathlib.Path(out)
    packed = gzip.compress(html.replace(MARK, tag.encode()), 9, mtime=0)
    (out / 'index.html.gz').write_bytes(packed)
    (out / 'app.tag').write_text(tag)


if __name__ == '__main__':
    main(*sys.argv[1:3])
