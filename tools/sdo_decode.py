#!/usr/bin/env python3
"""Offline decoder for raw L-BUS frame logs (lines containing 'STD <id> [<dlc>] <bytes>').

Reassembles the SDO uploads between control panel (0x241) and board (0x1C1) and prints
the last value of every object.  Usage: python3 sdo_decode.py capture.txt
"""
import collections
import re
import sys

req = None
seg = None
res = collections.OrderedDict()
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.search(r"STD (\w+) \[(\d)\] ?([0-9A-F ]*)", line)
    if not m:
        continue
    cid = m.group(1)
    b = [int(x, 16) for x in m.group(3).split()]
    if cid == "241" and b and b[0] == 0x40:
        req = (b[2] << 8 | b[1], b[3])
        seg = None
    elif cid == "1C1" and b and req:
        c = b[0]
        if c & 0xE0 == 0x40 and len(b) >= 8 and (b[2] << 8 | b[1], b[3]) == req:
            if c & 0x02:  # expedited
                n = 4 - ((c >> 2) & 3) if c & 1 else 4
                res[req] = ("exp", bytes(b[4:4 + n]))
            else:  # segmented
                seg = (req, int.from_bytes(bytes(b[4:8]), "little"), bytearray())
        elif c == 0x80:
            res[req] = ("abort", bytes(b[4:8]))
        elif seg and c & 0xE0 == 0x00:
            n = 7 - ((c >> 1) & 7)
            seg[2].extend(b[1:1 + n])
            if c & 1:
                res[seg[0]] = ("seg", bytes(seg[2]))
                seg = None

for (i, s), (t, v) in sorted(res.items()):
    if t == "seg":
        print(f"{i:04X}/{s:02X} seg {len(v):3d} {v.hex(' ')}")
    else:
        u = int.from_bytes(v, "little")
        print(f"{i:04X}/{s:02X} {t:5s} {v.hex(' '):12s} u={u}")
