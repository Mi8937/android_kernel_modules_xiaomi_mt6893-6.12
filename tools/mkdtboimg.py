#!/usr/bin/env python3
"""Pack one device tree blob into an Android dtbo image.

The layout is the one libufdt expects and mkdtimg writes: a 32-byte
big-endian table header, one 32-byte entry, then the blob itself.

Usage: mkdtboimg.py <input.dtbo> <output.img>
"""

import struct
import sys

MAGIC = 0xd7b7ab1e
HEADER_SIZE = 32
ENTRY_SIZE = 32
PAGE_SIZE = 4096


def pack(blob, page_size=PAGE_SIZE):
    data_offset = HEADER_SIZE + ENTRY_SIZE
    total = data_offset + len(blob)
    out = struct.pack(">8I", MAGIC, total, HEADER_SIZE, ENTRY_SIZE,
                      1, HEADER_SIZE, page_size, 0)
    out += struct.pack(">8I", len(blob), data_offset, 0, 0, 0, 0, 0, 0)
    return out + blob


def main(argv):
    if len(argv) != 3:
        sys.exit("usage: %s <input.dtbo> <output.img>" % argv[0])
    blob = open(argv[1], "rb").read()
    image = pack(blob)
    open(argv[2], "wb").write(image)
    print("%s: %d bytes (blob %d)" % (argv[2], len(image), len(blob)))


if __name__ == "__main__":
    main(sys.argv)
