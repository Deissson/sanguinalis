#!/usr/bin/env python3
"""sym.py MAP LOG: name the function behind each `panic VEC PC` line of a console log."""
import re, sys
syms = []
for line in open(sys.argv[1]):
    m = re.match(r"\s*([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)\s+\d+\s(.*)", line)
    if m and int(m[2], 16):
        syms.append((int(m[1], 16), int(m[2], 16), m[3].strip()))
for line in open(sys.argv[2], errors="replace"):
    m = re.search(r"panic (\w+) ([0-9a-f]+)", line)
    if m:
        pc = int(m[2], 16) - 1  # the return address of a call that never returns
        hit = [s for s in syms if s[0] <= pc < s[0] + s[1]]
        print(m[0], "in", min(hit, key=lambda s: s[1])[2] + "+0x%x" % (pc - min(hit, key=lambda s: s[1])[0]) if hit else "?")
