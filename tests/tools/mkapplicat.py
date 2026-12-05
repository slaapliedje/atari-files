#!/usr/bin/env python3
"""Makes tests/fixtures/APPLICAT.DAT from MagiC's own (open source) APPLICAT.DAT:
the *.DOC document type is renamed *.MOD and assigned to the first program,
whose path becomes C:\\BIN\\NEOVIEW.PRG (appended to the file). Everything else (icons) stays valid
for MagxDesk.   usage: mkapplicat.py MAGIC/APPLICAT.DAT OUT"""
import struct, sys
d = bytearray(open(sys.argv[1], 'rb').read())
magic, ver, nap, pap, nda, pda = struct.unpack('>4s5l', d[:24])
assert magic == b'AnKr'
s = lambda o: d[o:d.index(0, o)].decode('latin1')
apps = [struct.unpack('>llhll', d[pap + i * 18:pap + i * 18 + 18]) for i in range(nap)]
target = 0
path_off = len(d)
d += b'C:\\BIN\\NEOVIEW.PRG\0\0'
d[pap + 4:pap + 8] = struct.pack('>l', path_off)
for i in range(nda):
    o = pda + i * 12
    name, ap, icon = struct.unpack('>lll', d[o:o + 12])
    if s(name) == '*.DOC':
        d[name:name + 5] = b'*.MOD'
        d[o + 4:o + 8] = struct.pack('>l', target)
open(sys.argv[2], 'wb').write(d)
