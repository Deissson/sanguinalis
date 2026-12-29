#!/usr/bin/env python3
"""mkramfs.py OUT DEST=SRC...   (an empty SRC makes a directory)   Build the boot image read by vfs.blood `mount`.

Layout: u64 count, zero padding to 64 bytes, then `count` 128-byte entries {path[112], u64 offset, u64 size}
with directories (size = 2**64-1) before their contents, then page-aligned file data.
Identical contents are stored once, so hard-linked programs cost one entry each.
"""
import struct, sys

def main(out, specs):
    files = [s.split("=", 1) for s in specs]
    dirs = sorted({d for d, src in files if not src} | {"/".join(d.split("/")[:i]) for d, _ in files for i in range(1, len(d.split("/")))})
    files = [(d, src) for d, src in files if src]
    count = len(dirs) + len(files)
    pos = (64 + count * 128 + 4095) & ~4095
    table, data, seen = [(d, 0, 2**64 - 1) for d in dirs], bytearray(), {}
    for dest, src in files:
        blob = open(src, "rb").read()
        if blob not in seen:
            seen[blob] = pos + len(data)
            data += blob + bytes(-len(blob) % 4096)
        table.append((dest, seen[blob], len(blob)))
    head = struct.pack("<Q56x", count)
    for path, off, size in table:
        name = path.encode()
        assert len(name) <= 112 and len(name.split(b"/")[-1]) <= 57, path
        head += struct.pack("<112sQQ", name, off, size)
    with open(out, "wb") as f:
        f.write(head + bytes(pos - len(head)) + data)

main(sys.argv[1], sys.argv[2:])
