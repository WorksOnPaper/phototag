#!/usr/bin/env python3
"""Rename the tags inside a TAGMODEL.BIN. The network only gives numbers, so nothing has to be trained again.

    relabel.py TAGMODEL.BIN                       print the names
    relabel.py TAGMODEL.BIN names.txt OUT.BIN     write a copy with the names in names.txt: UTF-8, one to a line, same order
"""
import struct, sys

def names(b):
    if b[:4] != b'MTG1': sys.exit('not a TAGMODEL.BIN')
    n, nops = struct.unpack('<I', b[12:16])[0], struct.unpack('<I', b[8:12])[0]
    # header, layers of 48 bytes, then the data that the offsets in the header count from
    at = 32 + nops * 48 + struct.unpack('<I', b[16:20])[0]
    end = b.index(b'\0', at)
    old = b[at:end].decode().split('\n')
    if len(old) != n: sys.exit('the names are not where they should be')
    return at, end, old

def main(a):
    b = open(a[0], 'rb').read()
    at, end, old = names(b)
    if len(a) == 1: return print('\n'.join(old))
    new = [x.strip() for x in open(a[1], encoding='utf-8') if x.strip()]
    if len(new) != len(old): sys.exit('%d names wanted, %d given' % (len(old), len(new)))
    t = '\n'.join(new).encode()
    base = 32 + struct.unpack('<I', b[8:12])[0] * 48; size = struct.unpack('<I', b[24:28])[0]
    if len(t) <= end - at: b = b[:at] + t + b'\0' * (end - at - len(t)) + b[end:]
    else:                                   # longer than the old ones: after the data, and the header points there
        b = b[:base + size]; b += b'\0' * (-len(b) % 4)
        b = b[:16] + struct.pack('<I', len(b) - base) + b[20:] + t + b'\0'; size = len(b) - base
    b = b[:20] + bytes(4) + struct.pack('<I', size) + b[28:]; c = 0x811C9DC5       # the checksum, as in convert.py
    for (w,) in struct.iter_unpack('<I', b[:base + size] + b'\0' * (-(base + size) % 4)): c = ((c ^ w) * 16777619) & 0xFFFFFFFF
    b = b[:20] + struct.pack('<I', c) + b[24:] + b'\0' * (-len(b) % 4)
    if names(b)[2] != new: sys.exit('something went wrong, nothing written')
    open(a[2], 'wb').write(b)

if len(sys.argv) not in (2, 4): sys.exit(__doc__)
main(sys.argv[1:])
