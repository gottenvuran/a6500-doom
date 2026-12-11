#!/usr/bin/env python3
"""Find Thumb BL/BLX/B.W callers of target addresses in av-cam.bin. usage: xref.py ADDR..."""
import struct, sys, os, pickle
import os
FW = os.environ.get('AVCAM_BIN', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 're', 'fw', 'av-cam.bin'))
D = open(FW, 'rb').read()
BASE = 0x43541000
CACHE = FW + '.calls.pkl'
if os.path.exists(CACHE):
    calls = pickle.load(open(CACHE, 'rb'))
else:
    H = struct.unpack_from('<%dH' % (len(D) // 2), D)
    calls = {}
    for i in range(len(H) - 1):
        a, b = H[i], H[i + 1]
        if (a & 0xf800) == 0xf000 and (b & 0xd000) in (0xd000, 0xc000, 0x9000):
            S = (a >> 10) & 1; J1 = (b >> 13) & 1; J2 = (b >> 11) & 1
            I1 = 1 - (J1 ^ S); I2 = 1 - (J2 ^ S)
            off = (S << 24) | (I1 << 23) | (I2 << 22) | ((a & 0x3ff) << 12) | ((b & 0x7ff) << 1)
            if S: off -= 1 << 25
            pc = BASE + i * 2 + 4
            kind = {0xd000: 'bl', 0xc000: 'blx', 0x9000: 'b.w'}[b & 0xd000]
            t = pc + off
            if kind == 'blx': t &= ~3
            calls.setdefault(t, []).append((BASE + i * 2, kind))
    pickle.dump(calls, open(CACHE, 'wb'))
for x in sys.argv[1:]:
    t = int(x, 16) & ~1
    print(hex(t), [(hex(a), k) for a, k in calls.get(t, [])][:40])
