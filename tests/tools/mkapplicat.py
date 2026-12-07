#!/usr/bin/env python3
"""Writes a small MagxDesk APPLICAT.DAT for tests/v03magic.scr.

Layout (as Files reads it, see magic_lookup in src/desk.c): 'AnKr', a version,
then big-endian (count, offset) pairs for the program table (18-byte entries:
name offset, path offset or -1, ...) and the document type table (12-byte
entries: mask offset, program index, ...). Strings are NUL-terminated.
"""
import struct, sys

PROGRAMS = [                      # (name, path or None for "known by name only")
    ('NEOVIEW', r'C:\BIN\NEOVIEW.PRG'),
    ('MGIF', r'D:\MMEDIA\GRAPHICS\MGIF_5.PRG'),   # not on the test disk: falls back to zView
    ('POINTS', None),
]
TYPES = [('*.MOD', 0), ('*.TGA', 1), ('*.PNT', 2)]

def build():
    header = 48
    pap = header
    pda = pap + 18 * len(PROGRAMS)
    strings = bytearray()
    base = pda + 12 * len(TYPES)
    def s(text):
        off = base + len(strings)
        strings.extend(text.encode('latin-1') + b'\0')
        return off
    progs = b''.join(struct.pack('>ii10x', s(n), s(p) if p else -1) for n, p in PROGRAMS)
    types = b''.join(struct.pack('>ii4x', s(m), i) for m, i in TYPES)
    head = b'AnKr' + struct.pack('>I', 2) + struct.pack('>IIII', len(PROGRAMS), pap, len(TYPES), pda)
    head += bytes(header - len(head))
    return head + progs + types + bytes(strings)

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'APPLICAT.DAT'
    open(out, 'wb').write(build())
